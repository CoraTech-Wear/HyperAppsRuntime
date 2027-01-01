#include "hyperapps/launch_registry.h"

#include <string.h>

static int valid_app_id(const char *app_id) {
  size_t length = 0u;
  if (app_id == NULL) return 0;
  while (app_id[length] != '\0') {
    unsigned char ch = (unsigned char)app_id[length];
    if (length >= HA_BROKER_APP_ID_SIZE ||
        !((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
          (ch >= '0' && ch <= '9') || ch == '_' || ch == '-' || ch == '.'))
      return 0;
    ++length;
  }
  if (length == 0u) return 0;
  return 1;
}

ha_status_t ha_launch_registry_init(ha_launch_registry_t *registry,
                                    ha_launch_entry_t *entries,
                                    size_t capacity) {
  if (registry == NULL || entries == NULL || capacity == 0u ||
      capacity > SIZE_MAX / sizeof(*entries))
    return HA_ERR_INVALID_ARGUMENT;
  memset(registry, 0, sizeof(*registry));
  memset(entries, 0, capacity * sizeof(*entries));
  registry->entries = entries;
  registry->capacity = capacity;
  registry->initialized = 1u;
  return HA_OK;
}

ha_status_t ha_launch_registry_record(ha_launch_registry_t *registry,
                                      const char *app_id, uint32_t child_pid,
                                      const uint8_t nonce[HA_BROKER_LAUNCH_NONCE_SIZE],
                                      uint64_t broker_epoch) {
  size_t i;
  ha_launch_entry_t *free_entry = NULL;
  uint8_t nonce_nonzero = 0u;
  if (registry == NULL || registry->initialized == 0u || !valid_app_id(app_id) ||
      child_pid == 0u || nonce == NULL || broker_epoch == 0u)
    return HA_ERR_INVALID_ARGUMENT;
  for (i = 0u; i < HA_BROKER_LAUNCH_NONCE_SIZE; ++i) nonce_nonzero |= nonce[i];
  if (nonce_nonzero == 0u) return HA_ERR_INVALID_ARGUMENT;
  for (i = 0u; i < registry->capacity; ++i) {
    ha_launch_entry_t *entry = &registry->entries[i];
    if (entry->active == 0u) { if (free_entry == NULL) free_entry = entry; continue; }
    if (entry->child_pid == child_pid || memcmp(entry->nonce, nonce, sizeof(entry->nonce)) == 0)
      return HA_ERR_BUSY;
  }
  if (free_entry == NULL) return HA_ERR_LIMIT;
  memset(free_entry, 0, sizeof(*free_entry));
  memcpy(free_entry->app_id, app_id, strlen(app_id) + 1u);
  memcpy(free_entry->nonce, nonce, sizeof(free_entry->nonce));
  free_entry->child_pid = child_pid;
  free_entry->broker_epoch = broker_epoch;
  free_entry->active = 1u;
  return HA_OK;
}

static ha_launch_entry_t *find_registration(
    ha_launch_registry_t *registry,
    const ha_broker_registration_t *registration,
    uint64_t broker_epoch) {
  size_t i;
  /* The public registration struct may be caller-constructed; never pass an
   * unterminated app_id to strcmp(). */
  if (memchr(registration->app_id, '\0', sizeof(registration->app_id)) == NULL ||
      !valid_app_id(registration->app_id) || registration->child_pid == 0u)
    return NULL;
  for (i = 0u; i < registry->capacity; ++i) {
    ha_launch_entry_t *entry = &registry->entries[i];
    if (entry->active != 0u && entry->broker_epoch == broker_epoch &&
        entry->child_pid == registration->child_pid &&
        strcmp(entry->app_id, registration->app_id) == 0 &&
        memcmp(entry->nonce, registration->launch_nonce,
               sizeof(entry->nonce)) == 0)
      return entry;
  }
  return NULL;
}

ha_status_t ha_launch_registry_begin_match(
    ha_launch_registry_t *registry,
    const ha_broker_registration_t *registration,
    uint64_t broker_epoch,
    const char **out_trusted_app_id) {
  ha_launch_entry_t *entry;
  if (registry == NULL || registry->initialized == 0u || registration == NULL ||
      out_trusted_app_id == NULL || broker_epoch == 0u)
    return HA_ERR_INVALID_ARGUMENT;
  *out_trusted_app_id = NULL;
  entry = find_registration(registry, registration, broker_epoch);
  if (entry == NULL || entry->channel_pending != 0u ||
      entry->channel_registered != 0u)
    return HA_ERR_PERMISSION;
  entry->channel_pending = 1u;
  *out_trusted_app_id = entry->app_id;
  return HA_OK;
}

ha_status_t ha_launch_registry_commit_match(
    ha_launch_registry_t *registry,
    const ha_broker_registration_t *registration,
    uint64_t broker_epoch) {
  ha_launch_entry_t *entry;
  if (registry == NULL || registry->initialized == 0u || registration == NULL ||
      broker_epoch == 0u)
    return HA_ERR_INVALID_ARGUMENT;
  entry = find_registration(registry, registration, broker_epoch);
  if (entry == NULL || entry->channel_pending == 0u ||
      entry->channel_registered != 0u)
    return HA_ERR_PERMISSION;
  entry->channel_pending = 0u;
  entry->channel_registered = 1u;
  return HA_OK;
}

ha_status_t ha_launch_registry_abort_match(
    ha_launch_registry_t *registry,
    const ha_broker_registration_t *registration,
    uint64_t broker_epoch) {
  ha_launch_entry_t *entry;
  if (registry == NULL || registry->initialized == 0u || registration == NULL ||
      broker_epoch == 0u)
    return HA_ERR_INVALID_ARGUMENT;
  entry = find_registration(registry, registration, broker_epoch);
  if (entry == NULL || entry->channel_pending == 0u ||
      entry->channel_registered != 0u)
    return HA_ERR_PERMISSION;
  entry->channel_pending = 0u;
  return HA_OK;
}

ha_status_t ha_launch_registry_match(ha_launch_registry_t *registry,
                                     const ha_broker_registration_t *registration,
                                     uint64_t broker_epoch,
                                     const char **out_trusted_app_id) {
  ha_status_t status = ha_launch_registry_begin_match(
      registry, registration, broker_epoch, out_trusted_app_id);
  if (status != HA_OK) return status;
  status = ha_launch_registry_commit_match(registry, registration, broker_epoch);
  if (status != HA_OK) *out_trusted_app_id = NULL;
  return status;
}

size_t ha_launch_registry_revoke_pid(ha_launch_registry_t *registry,
                                     uint32_t child_pid) {
  size_t i, count = 0u;
  if (registry == NULL || registry->initialized == 0u || child_pid == 0u) return 0u;
  for (i = 0u; i < registry->capacity; ++i) {
    ha_launch_entry_t *entry = &registry->entries[i];
    if (entry->active != 0u && entry->child_pid == child_pid) {
      memset(entry, 0, sizeof(*entry)); ++count;
    }
  }
  return count;
}

size_t ha_launch_registry_revoke_epoch(ha_launch_registry_t *registry,
                                       uint64_t broker_epoch) {
  size_t i, count = 0u;
  if (registry == NULL || registry->initialized == 0u || broker_epoch == 0u) return 0u;
  for (i = 0u; i < registry->capacity; ++i) {
    ha_launch_entry_t *entry = &registry->entries[i];
    if (entry->active != 0u && entry->broker_epoch == broker_epoch) {
      memset(entry, 0, sizeof(*entry)); ++count;
    }
  }
  return count;
}

ha_status_t ha_launch_registry_bind_slot(
    ha_launch_registry_t *registry,
    const ha_broker_registration_t *registration,
    uint64_t broker_epoch,
    uint32_t slot_index) {
  ha_launch_entry_t *entry;
  size_t i;
  if (registry == NULL || registry->initialized == 0u ||
      registration == NULL || broker_epoch == 0u)
    return HA_ERR_INVALID_ARGUMENT;
  entry = find_registration(registry, registration, broker_epoch);
  if (entry == NULL || entry->channel_pending != 0u ||
      entry->channel_registered == 0u || entry->slot_registered != 0u)
    return HA_ERR_PERMISSION;
  for (i = 0u; i < registry->capacity; ++i) {
    if (registry->entries[i].slot_registered != 0u &&
        registry->entries[i].slot_index == slot_index)
      return HA_ERR_BUSY;
  }
  entry->slot_index = slot_index;
  entry->slot_registered = 1u;
  return HA_OK;
}

ha_status_t ha_launch_registry_unbind_slot(
    ha_launch_registry_t *registry,
    uint32_t slot_index) {
  size_t i;
  if (registry == NULL || registry->initialized == 0u)
    return HA_ERR_INVALID_ARGUMENT;
  for (i = 0u; i < registry->capacity; ++i) {
    ha_launch_entry_t *entry = &registry->entries[i];
    if (entry->active != 0u && entry->slot_registered != 0u &&
        entry->slot_index == slot_index) {
      entry->slot_index = 0u;
      entry->slot_registered = 0u;
      return HA_OK;
    }
  }
  return HA_ERR_NOT_FOUND;
}
