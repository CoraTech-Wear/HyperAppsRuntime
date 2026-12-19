#include "hyperapps/app_registry.h"

#include <string.h>
#include <stdint.h>

static int valid_id(const char *value) {
  size_t i;
  if (value == NULL || value[0] == '\0') return 0;
  for (i = 0u; i <= HA_APP_REGISTRY_ID_MAX && value[i] != '\0'; ++i) {
    unsigned char c = (unsigned char)value[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) return 0;
  }
  return i > 0u && i <= HA_APP_REGISTRY_ID_MAX;
}

static int valid_digest(const char *value) {
  size_t i;
  if (value == NULL) return 0;
  for (i = 0u; i < HA_APP_REGISTRY_DIGEST_HEX_SIZE; ++i) {
    unsigned char c = (unsigned char)value[i];
    if (c == '\\0' ||
        !((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
          (c >= 'A' && c <= 'F'))) return 0;
  }
  return value[HA_APP_REGISTRY_DIGEST_HEX_SIZE] == '\0';
}

static size_t find_index(const ha_app_registry_t *registry, const char *app_id) {
  size_t i;
  for (i = 0u; i < registry->capacity; ++i) {
    if (registry->records[i].registered != 0u &&
        strcmp(registry->records[i].app_id, app_id) == 0) return i;
  }
  return registry->capacity;
}

ha_status_t ha_app_registry_init(ha_app_registry_t *registry,
                                 ha_app_record_t *records,
                                 size_t capacity) {
  if (registry == NULL || records == NULL || capacity == 0u ||
      capacity > SIZE_MAX / sizeof(*records)) return HA_ERR_INVALID_ARGUMENT;
  memset(registry, 0, sizeof(*registry));
  memset(records, 0, capacity * sizeof(*records));
  registry->records = records;
  registry->capacity = capacity;
  registry->initialized = 1u;
  return HA_OK;
}

ha_status_t ha_app_registry_register(ha_app_registry_t *registry,
                                     const ha_app_record_t *record) {
  size_t i;
  size_t free_index;
  if (registry == NULL || record == NULL || registry->initialized == 0u ||
      !valid_id(record->app_id) || !valid_digest(record->package_digest) ||
      !valid_digest(record->manifest_digest) || record->enabled > 1u) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  if (find_index(registry, record->app_id) != registry->capacity) return HA_ERR_BUSY;
  free_index = registry->capacity;
  for (i = 0u; i < registry->capacity; ++i) {
    if (registry->records[i].registered == 0u) { free_index = i; break; }
  }
  if (free_index == registry->capacity) return HA_ERR_LIMIT;
  registry->records[free_index] = *record;
  registry->records[free_index].registered = 1u;
  return HA_OK;
}

ha_status_t ha_app_registry_set_enabled(ha_app_registry_t *registry,
                                        const char *app_id,
                                        uint8_t enabled) {
  size_t index;
  if (registry == NULL || app_id == NULL || registry->initialized == 0u ||
      enabled > 1u || !valid_id(app_id)) return HA_ERR_INVALID_ARGUMENT;
  index = find_index(registry, app_id);
  if (index == registry->capacity) return HA_ERR_NOT_FOUND;
  registry->records[index].enabled = enabled;
  return HA_OK;
}

ha_status_t ha_app_registry_resolve_peer(
    const ha_app_registry_t *registry, uint32_t uid, uint32_t gid,
    char out_app_id[HA_APP_REGISTRY_ID_MAX + 1u]) {
  size_t i;
  size_t matches = 0u;
  const ha_app_record_t *match = NULL;
  if (registry == NULL || out_app_id == NULL || registry->initialized == 0u)
    return HA_ERR_INVALID_ARGUMENT;
  out_app_id[0] = '\0';
  for (i = 0u; i < registry->capacity; ++i) {
    const ha_app_record_t *record = &registry->records[i];
    if (record->registered != 0u && record->enabled != 0u &&
        record->uid == uid && record->gid == gid) {
      matches++;
      match = record;
    }
  }
  if (matches == 0u) return HA_ERR_NOT_FOUND;
  if (matches != 1u || match == NULL) return HA_ERR_PERMISSION;
  memcpy(out_app_id, match->app_id, strlen(match->app_id) + 1u);
  return HA_OK;
}

ha_status_t ha_app_registry_find(const ha_app_registry_t *registry,
                                 const char *app_id,
                                 ha_app_record_t *out_record) {
  size_t index;
  if (registry == NULL || app_id == NULL || out_record == NULL ||
      registry->initialized == 0u || !valid_id(app_id)) return HA_ERR_INVALID_ARGUMENT;
  index = find_index(registry, app_id);
  if (index == registry->capacity) return HA_ERR_NOT_FOUND;
  *out_record = registry->records[index];
  return HA_OK;
}
