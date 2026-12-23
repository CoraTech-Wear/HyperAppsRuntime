#ifndef HYPERAPPS_SERVICE_POLICY_H
#define HYPERAPPS_SERVICE_POLICY_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/router.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HA_SERVICE_POLICY_ID_MAX 63u

typedef struct ha_service_permission {
  char app_id[HA_SERVICE_POLICY_ID_MAX + 1u];
  char service_id[HA_SERVICE_POLICY_ID_MAX + 1u];
  char method[HA_SERVICE_POLICY_ID_MAX + 1u];
  uint8_t active;
} ha_service_permission_t;

typedef struct ha_service_policy {
  ha_service_permission_t *permissions;
  size_t capacity;
  uint8_t initialized;
} ha_service_policy_t;

/* Caller owns permission storage. All operations are owner-thread-only. */
HA_API ha_status_t ha_service_policy_init(
    ha_service_policy_t *policy,
    ha_service_permission_t *permissions,
    size_t capacity);

/* Grant one exact app/service/method tuple. Wildcards are intentionally unsupported. */
HA_API ha_status_t ha_service_policy_grant(
    ha_service_policy_t *policy,
    const char *app_id,
    const char *service_id,
    const char *method);

/* Revoke one exact permission tuple. */
HA_API ha_status_t ha_service_policy_revoke(
    ha_service_policy_t *policy,
    const char *app_id,
    const char *service_id,
    const char *method);

/* Deny by default; suitable as ha_service_authorize_fn callback. */
HA_API ha_status_t ha_service_policy_authorize(
    void *context,
    const char *authenticated_app_id,
    const char *service_id,
    const char *method);

#ifdef __cplusplus
}
#endif
#endif
