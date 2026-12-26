#ifndef HYPERAPPS_ROUTER_H
#define HYPERAPPS_ROUTER_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/service.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef ha_status_t (*ha_service_authorize_fn)(
    void *context,
    const char *authenticated_app_id,
    const char *service_id,
    const char *method);

typedef struct ha_service_router {
    ha_service_manager_t *manager;
    ha_service_authorize_fn authorize;
    void *authorize_context;
    uint8_t initialized;
} ha_service_router_t;

/*
 * The router is owner-thread-only. authenticated_app_id MUST come from the
 * authenticated HAIP session or a trusted in-process host context; never use
 * an app ID copied from request JSON or an untrusted message field.
 */
HA_API ha_status_t ha_service_router_init(
    ha_service_router_t *router,
    ha_service_manager_t *manager,
    ha_service_authorize_fn authorize,
    void *authorize_context);

/*
 * Authorize before starting/acquiring a service, invoke it with the trusted
 * caller identity, and release the service reference on every exit path.
 * Request and response buffers are borrowed for this call only.
 */
HA_API ha_status_t ha_service_router_dispatch(
    ha_service_router_t *router,
    const char *authenticated_app_id,
    const char *service_id,
    const char *method,
    const char *request_json,
    size_t request_size,
    uint64_t now_ms,
    char *response_json,
    size_t response_capacity,
    size_t *out_response_size);

#ifdef __cplusplus
}
#endif
#endif
