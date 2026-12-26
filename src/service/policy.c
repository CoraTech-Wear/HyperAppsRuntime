#include "hyperapps/service_policy.h"

#include <stdint.h>
#include <string.h>

static int policy_valid_id(const char *value) {
  size_t i;
  if (value == NULL || value[0] == '\0') return 0;
  for (i = 0u; i <= HA_SERVICE_POLICY_ID_MAX && value[i] != '\0'; ++i) {
    unsigned char ch = (unsigned char)value[i];
    if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
          (ch >= '0' && ch <= '9') || ch == '_' || ch == '.' || ch == '-')) return 0;
  }
  return i > 0u && i <= HA_SERVICE_POLICY_ID_MAX;
}

static size_t policy_find(const ha_service_policy_t *policy,
                          const char *app_id,
                          const char *service_id,
                          const char *method) {
  size_t i;
  for (i = 0u; i < policy->capacity; ++i) {
    const ha_service_permission_t *entry = &policy->permissions[i];
    if (entry->active != 0u && strcmp(entry->app_id, app_id) == 0 &&
        strcmp(entry->service_id, service_id) == 0 &&
        strcmp(entry->method, method) == 0) return i;
  }
  return policy->capacity;
}

ha_status_t ha_service_policy_init(ha_service_policy_t *policy,
                                   ha_service_permission_t *permissions,
                                   size_t capacity) {
  if (policy == NULL || permissions == NULL || capacity == 0u ||
      capacity > SIZE_MAX / sizeof(*permissions)) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  memset(policy, 0, sizeof(*policy));
  memset(permissions, 0, capacity * sizeof(*permissions));
  policy->permissions = permissions;
  policy->capacity = capacity;
  policy->initialized = 1u;
  return HA_OK;
}

ha_status_t ha_service_policy_grant(ha_service_policy_t *policy,
                                    const char *app_id,
                                    const char *service_id,
                                    const char *method) {
  size_t i;
  if (policy == NULL || policy->initialized == 0u ||
      !policy_valid_id(app_id) || !policy_valid_id(service_id) ||
      !policy_valid_id(method)) return HA_ERR_INVALID_ARGUMENT;
  if (policy_find(policy, app_id, service_id, method) != policy->capacity) {
    return HA_ERR_BUSY;
  }
  for (i = 0u; i < policy->capacity; ++i) {
    ha_service_permission_t *entry = &policy->permissions[i];
    if (entry->active == 0u) {
      (void)strcpy(entry->app_id, app_id);
      (void)strcpy(entry->service_id, service_id);
      (void)strcpy(entry->method, method);
      entry->active = 1u;
      return HA_OK;
    }
  }
  return HA_ERR_LIMIT;
}

ha_status_t ha_service_policy_revoke(ha_service_policy_t *policy,
                                     const char *app_id,
                                     const char *service_id,
                                     const char *method) {
  size_t index;
  if (policy == NULL || policy->initialized == 0u ||
      !policy_valid_id(app_id) || !policy_valid_id(service_id) ||
      !policy_valid_id(method)) return HA_ERR_INVALID_ARGUMENT;
  index = policy_find(policy, app_id, service_id, method);
  if (index == policy->capacity) return HA_ERR_NOT_FOUND;
  memset(&policy->permissions[index], 0, sizeof(policy->permissions[index]));
  return HA_OK;
}

ha_status_t ha_service_policy_authorize(void *context,
                                        const char *authenticated_app_id,
                                        const char *service_id,
                                        const char *method) {
  ha_service_policy_t *policy = (ha_service_policy_t *)context;
  if (policy == NULL || policy->initialized == 0u ||
      !policy_valid_id(authenticated_app_id) || !policy_valid_id(service_id) ||
      !policy_valid_id(method)) return HA_ERR_INVALID_ARGUMENT;
  return policy_find(policy, authenticated_app_id, service_id, method) != policy->capacity
      ? HA_OK : HA_ERR_PERMISSION;
}
