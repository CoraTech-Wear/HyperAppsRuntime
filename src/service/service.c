#include "hyperapps/service.h"

#include <limits.h>
#include <string.h>

static int valid_identifier(const char *value, size_t max_length) {
  size_t i;
  if (value == NULL || value[0] == '\0') return 0;
  for (i = 0u; i <= max_length && value[i] != '\0'; ++i) {
    unsigned char c = (unsigned char)value[i];
    if (!((c >= (unsigned char)'a' && c <= (unsigned char)'z') ||
          (c >= (unsigned char)'A' && c <= (unsigned char)'Z') ||
          (c >= (unsigned char)'0' && c <= (unsigned char)'9') ||
          c == (unsigned char)'_' || c == (unsigned char)'.' ||
          c == (unsigned char)'-')) return 0;
  }
  return i > 0u && i <= max_length;
}

static size_t find_entry(const ha_service_manager_t *manager, const char *id) {
  size_t i;
  for (i = 0u; i < manager->capacity; ++i) {
    if (manager->entries[i].registered != 0u &&
        strcmp(manager->entries[i].descriptor.service_id, id) == 0) return i;
  }
  return manager->capacity;
}

static ha_service_entry_t *resolve_ref(ha_service_manager_t *manager, ha_service_ref_t ref) {
  ha_service_entry_t *entry;
  if (ref.slot_index >= manager->capacity) return NULL;
  entry = &manager->entries[ref.slot_index];
  if (entry->registered == 0u || entry->generation != ref.generation) return NULL;
  return entry;
}

ha_status_t ha_service_manager_init(ha_service_manager_t *manager,
                                    ha_service_entry_t *entries,
                                    size_t capacity) {
  size_t i;
  if (manager == NULL || entries == NULL || capacity == 0u ||
      capacity > (size_t)UINT32_MAX ||
      capacity > SIZE_MAX / sizeof(*entries)) return HA_ERR_INVALID_ARGUMENT;
  memset(manager, 0, sizeof(*manager));
  memset(entries, 0, capacity * sizeof(*entries));
  for (i = 0u; i < capacity; ++i) entries[i].generation = 1u;
  manager->entries = entries;
  manager->capacity = capacity;
  manager->initialized = 1u;
  return HA_OK;
}

ha_status_t ha_service_register(ha_service_manager_t *manager,
                                const ha_service_descriptor_t *descriptor) {
  size_t i;
  size_t free_index;
  if (manager == NULL || descriptor == NULL || manager->initialized == 0u ||
      descriptor->struct_size < sizeof(*descriptor) ||
      !valid_identifier(descriptor->service_id, HA_SERVICE_ID_MAX) ||
      descriptor->start == NULL || descriptor->stop == NULL ||
      descriptor->invoke == NULL ||
      (descriptor->execution != HA_SERVICE_EXEC_RESIDENT &&
       descriptor->execution != HA_SERVICE_EXEC_PROCESS)) return HA_ERR_INVALID_ARGUMENT;
  if (find_entry(manager, descriptor->service_id) != manager->capacity) return HA_ERR_BUSY;
  free_index = manager->capacity;
  for (i = 0u; i < manager->capacity; ++i) {
    if (manager->entries[i].registered == 0u) { free_index = i; break; }
  }
  if (free_index == manager->capacity) return HA_ERR_LIMIT;
  manager->entries[free_index].descriptor = *descriptor;
  manager->entries[free_index].instance = NULL;
  manager->entries[free_index].idle_since_ms = 0u;
  manager->entries[free_index].reference_count = 0u;
  manager->entries[free_index].active_calls = 0u;
  manager->entries[free_index].state = HA_SERVICE_STOPPED;
  manager->entries[free_index].registered = 1u;
  return HA_OK;
}

ha_status_t ha_service_unregister(ha_service_manager_t *manager, const char *service_id) {
  size_t index;
  ha_service_entry_t *entry;
  ha_status_t status;
  uint32_t generation;
  if (manager == NULL || service_id == NULL || manager->initialized == 0u)
    return HA_ERR_INVALID_ARGUMENT;
  index = find_entry(manager, service_id);
  if (index == manager->capacity) return HA_ERR_NOT_FOUND;
  entry = &manager->entries[index];
  if (entry->reference_count != 0u || entry->active_calls != 0u) return HA_ERR_BUSY;
  if (entry->state == HA_SERVICE_RUNNING) {
    status = entry->descriptor.stop(entry->descriptor.context, entry->instance);
    if (status != HA_OK) return status;
  }
  generation = entry->generation + 1u;
  if (generation == 0u) generation = 1u;
  memset(entry, 0, sizeof(*entry));
  entry->generation = generation;
  return HA_OK;
}

ha_status_t ha_service_acquire(ha_service_manager_t *manager,
                               const char *service_id,
                               uint64_t now_ms,
                               ha_service_ref_t *out_ref) {
  size_t index;
  ha_service_entry_t *entry;
  ha_status_t status;
  void *instance = NULL;
  if (manager == NULL || service_id == NULL || out_ref == NULL ||
      manager->initialized == 0u) return HA_ERR_INVALID_ARGUMENT;
  out_ref->slot_index = 0u;
  out_ref->generation = 0u;
  index = find_entry(manager, service_id);
  if (index == manager->capacity) return HA_ERR_NOT_FOUND;
  entry = &manager->entries[index];
  if (entry->reference_count == UINT32_MAX) return HA_ERR_LIMIT;
  if (entry->state == HA_SERVICE_STOPPED) {
    status = entry->descriptor.start(entry->descriptor.context, &instance);
    if (status != HA_OK) return status;
    entry->instance = instance;
    entry->state = HA_SERVICE_RUNNING;
  }
  entry->reference_count++;
  entry->idle_since_ms = now_ms;
  out_ref->slot_index = (uint32_t)index;
  out_ref->generation = entry->generation;
  return HA_OK;
}

ha_status_t ha_service_release(ha_service_manager_t *manager,
                               ha_service_ref_t ref,
                               uint64_t now_ms) {
  ha_service_entry_t *entry;
  if (manager == NULL || manager->initialized == 0u) return HA_ERR_INVALID_ARGUMENT;
  entry = resolve_ref(manager, ref);
  if (entry == NULL) return HA_ERR_NOT_FOUND;
  if (entry->reference_count == 0u) return HA_ERR_BAD_STATE;
  entry->reference_count--;
  if (entry->reference_count == 0u && entry->active_calls == 0u)
    entry->idle_since_ms = now_ms;
  return HA_OK;
}

ha_status_t ha_service_invoke(ha_service_manager_t *manager,
                              ha_service_ref_t ref,
                              const char *caller_app_id,
                              const char *method,
                              const char *request_json,
                              size_t request_size,
                              char *response_json,
                              size_t response_capacity,
                              size_t *out_response_size) {
  ha_service_entry_t *entry;
  ha_status_t status;
  if (manager == NULL || caller_app_id == NULL || method == NULL ||
      request_json == NULL || response_json == NULL || response_capacity == 0u ||
      out_response_size == NULL || manager->initialized == 0u ||
      !valid_identifier(caller_app_id, HA_SERVICE_APP_ID_MAX) ||
      !valid_identifier(method, HA_SERVICE_ID_MAX)) return HA_ERR_INVALID_ARGUMENT;
  *out_response_size = 0u;
  entry = resolve_ref(manager, ref);
  if (entry == NULL) return HA_ERR_NOT_FOUND;
  if (entry->state != HA_SERVICE_RUNNING || entry->reference_count == 0u)
    return HA_ERR_BAD_STATE;
  if (entry->active_calls == UINT32_MAX) return HA_ERR_LIMIT;
  entry->active_calls++;
  status = entry->descriptor.invoke(entry->descriptor.context, entry->instance,
                                    caller_app_id, method, request_json, request_size,
                                    response_json, response_capacity, out_response_size);
  entry->active_calls--;
  if (status == HA_OK && *out_response_size > response_capacity) {
    *out_response_size = 0u;
    status = HA_ERR_LIMIT;
  }
  if (entry->reference_count == 0u && entry->active_calls == 0u)
    entry->idle_since_ms = 0u;
  return status;
}

ha_status_t ha_service_collect_idle(ha_service_manager_t *manager,
                                    uint64_t now_ms,
                                    size_t *out_stopped_count) {
  size_t i;
  size_t stopped = 0u;
  ha_status_t first_error = HA_OK;
  if (manager == NULL || out_stopped_count == NULL || manager->initialized == 0u)
    return HA_ERR_INVALID_ARGUMENT;
  *out_stopped_count = 0u;
  for (i = 0u; i < manager->capacity; ++i) {
    ha_service_entry_t *entry = &manager->entries[i];
    uint64_t elapsed;
    ha_status_t status;
    if (entry->registered == 0u || entry->state != HA_SERVICE_RUNNING ||
        entry->reference_count != 0u || entry->active_calls != 0u) continue;
    elapsed = now_ms >= entry->idle_since_ms ? now_ms - entry->idle_since_ms : 0u;
    if (elapsed < entry->descriptor.idle_timeout_ms) continue;
    status = entry->descriptor.stop(entry->descriptor.context, entry->instance);
    if (status != HA_OK) {
      entry->idle_since_ms = now_ms;
      if (first_error == HA_OK) first_error = status;
      continue;
    }
    entry->instance = NULL;
    entry->state = HA_SERVICE_STOPPED;
    entry->idle_since_ms = 0u;
    stopped++;
  }
  *out_stopped_count = stopped;
  return first_error;
}
