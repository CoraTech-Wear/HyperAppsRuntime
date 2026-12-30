#include "hyperapps/module_pending.h"

#include <string.h>

static int valid_id(const char *value) {
  size_t i;
  if (value == NULL || value[0] == '\0') return 0;
  for (i = 0u; i <= HA_MODULE_PROVIDER_ID_MAX && value[i] != '\0'; ++i) {
    unsigned char ch = (unsigned char)value[i];
    if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
          (ch >= '0' && ch <= '9') || ch == '_' || ch == '-' || ch == '.'))
      return 0;
  }
  return i > 0u && i <= HA_MODULE_PROVIDER_ID_MAX;
}

static int valid_status(ha_status_t status) {
  return status == HA_OK || status == HA_ERR_INVALID_ARGUMENT ||
      status == HA_ERR_NOT_SUPPORTED || status == HA_ERR_NO_MEMORY ||
      status == HA_ERR_BUSY || status == HA_ERR_TIMEOUT ||
      status == HA_ERR_PERMISSION || status == HA_ERR_IO ||
      status == HA_ERR_INTERNAL || status == HA_ERR_BAD_STATE ||
      status == HA_ERR_ABI_MISMATCH || status == HA_ERR_LIMIT ||
      status == HA_ERR_NOT_FOUND || status == HA_ERR_CANCELLED ||
      status == HA_ERR_DISCONNECTED;
}

static void finish(ha_module_pending_t *pending,
                   ha_module_pending_entry_t *entry, ha_status_t status,
                   int send_cancel) {
  ha_module_result_t result;
  ha_module_completion_fn callback = entry->completion;
  void *user_data = entry->user_data;
  ha_module_request_id_t request_id = entry->request_id;
  char provider[HA_MODULE_PROVIDER_ID_MAX + 1u];
  memcpy(provider, entry->provider_app_id, sizeof(provider));
  memset(entry, 0, sizeof(*entry));
  if (send_cancel && pending->cancel_dispatch != NULL)
    pending->cancel_dispatch(pending->cancel_context, provider, request_id);
  if (callback != NULL) {
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);
    result.status = status;
    callback(user_data, request_id, &result);
  }
}

ha_status_t ha_module_pending_init(
    ha_module_pending_t *pending, ha_module_pending_entry_t *storage,
    size_t capacity, ha_module_cancel_dispatch_fn cancel_dispatch,
    void *cancel_context) {
  if (pending == NULL || storage == NULL || capacity == 0u ||
      capacity > HA_MODULE_PENDING_MAX) return HA_ERR_INVALID_ARGUMENT;
  memset(pending, 0, sizeof(*pending));
  memset(storage, 0, capacity * sizeof(*storage));
  pending->entries = storage;
  pending->capacity = capacity;
  pending->cancel_dispatch = cancel_dispatch;
  pending->cancel_context = cancel_context;
  pending->initialized = 1u;
  return HA_OK;
}

ha_status_t ha_module_pending_add(
    ha_module_pending_t *pending, ha_module_request_id_t request_id,
    const char *caller_app_id, const char *provider_app_id,
    uint64_t deadline_monotonic_ms, ha_module_completion_fn completion,
    void *user_data) {
  size_t i, free_slot;
  if (pending == NULL || pending->initialized == 0u || request_id == 0u ||
      !valid_id(caller_app_id) || !valid_id(provider_app_id) ||
      completion == NULL) return HA_ERR_INVALID_ARGUMENT;
  free_slot = pending->capacity;
  for (i = 0u; i < pending->capacity; ++i) {
    if (pending->entries[i].active == 0u) {
      if (free_slot == pending->capacity) free_slot = i;
    } else if (pending->entries[i].request_id == request_id) {
      return HA_ERR_BUSY;
    }
  }
  if (free_slot == pending->capacity) return HA_ERR_LIMIT;
  pending->entries[free_slot].request_id = request_id;
  pending->entries[free_slot].deadline_monotonic_ms = deadline_monotonic_ms;
  memcpy(pending->entries[free_slot].caller_app_id, caller_app_id,
         strlen(caller_app_id) + 1u);
  memcpy(pending->entries[free_slot].provider_app_id, provider_app_id,
         strlen(provider_app_id) + 1u);
  pending->entries[free_slot].completion = completion;
  pending->entries[free_slot].user_data = user_data;
  pending->entries[free_slot].active = 1u;
  return HA_OK;
}

ha_status_t ha_module_pending_complete(
    ha_module_pending_t *pending, ha_module_request_id_t request_id,
    const ha_module_result_t *result) {
  size_t i;
  if (pending == NULL || pending->initialized == 0u || request_id == 0u ||
      result == NULL || result->struct_size < sizeof(*result) ||
      !valid_status(result->status) ||
      result->value_count > HA_MODULE_VALUE_MAX_COUNT ||
      (result->value_count != 0u && result->values == NULL))
    return HA_ERR_INVALID_ARGUMENT;
  for (i = 0u; i < pending->capacity; ++i) {
    ha_module_pending_entry_t *entry = &pending->entries[i];
    if (entry->active != 0u && entry->request_id == request_id) {
      ha_module_completion_fn callback = entry->completion;
      void *user_data = entry->user_data;
      memset(entry, 0, sizeof(*entry));
      callback(user_data, request_id, result);
      return HA_OK;
    }
  }
  return HA_ERR_NOT_FOUND;
}

ha_status_t ha_module_pending_cancel(
    ha_module_pending_t *pending, ha_module_request_id_t request_id) {
  size_t i;
  if (pending == NULL || pending->initialized == 0u || request_id == 0u)
    return HA_ERR_INVALID_ARGUMENT;
  for (i = 0u; i < pending->capacity; ++i) {
    ha_module_pending_entry_t *entry = &pending->entries[i];
    if (entry->active != 0u && entry->request_id == request_id) {
      char provider[HA_MODULE_PROVIDER_ID_MAX + 1u];
      memcpy(provider, entry->provider_app_id, sizeof(provider));
      if (pending->cancel_dispatch != NULL)
        pending->cancel_dispatch(pending->cancel_context, provider, request_id);
      finish(pending, entry, HA_ERR_CANCELLED, 1);
      return HA_OK;
    }
  }
  return HA_ERR_NOT_FOUND;
}

size_t ha_module_pending_expire(ha_module_pending_t *pending, uint64_t now_ms) {
  size_t i, count = 0u;
  if (pending == NULL || pending->initialized == 0u) return 0u;
  for (i = 0u; i < pending->capacity; ++i) {
    ha_module_pending_entry_t *entry = &pending->entries[i];
    if (entry->active != 0u && entry->deadline_monotonic_ms != 0u &&
        entry->deadline_monotonic_ms <= now_ms) {
      finish(pending, entry, HA_ERR_TIMEOUT, 1);
      ++count;
    }
  }
  return count;
}

size_t ha_module_pending_provider_stopped(
    ha_module_pending_t *pending, const char *provider_app_id) {
  size_t i, count = 0u;
  if (pending == NULL || pending->initialized == 0u ||
      !valid_id(provider_app_id)) return 0u;
  for (i = 0u; i < pending->capacity; ++i) {
    ha_module_pending_entry_t *entry = &pending->entries[i];
    if (entry->active != 0u &&
        strcmp(entry->provider_app_id, provider_app_id) == 0) {
      finish(pending, entry, HA_ERR_DISCONNECTED, 0);
      ++count;
    }
  }
  return count;
}
