#ifndef HYPERAPPS_MODULE_ROUTER_H
#define HYPERAPPS_MODULE_ROUTER_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/module_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HA_MODULE_ROUTER_MAX_ROUTES 64u
#define HA_MODULE_PROVIDER_ID_MAX 63u

typedef ha_status_t (*ha_module_authorize_fn)(
    void *context,
    const char *authenticated_caller_app_id,
    const char *provider_app_id,
    const char *interface_id,
    const char *method_id);

typedef struct ha_module_route {
    char provider_app_id[HA_MODULE_PROVIDER_ID_MAX + 1u];
    char interface_id[HA_MODULE_INTERFACE_ID_MAX + 1u];
    char method_id[HA_MODULE_METHOD_ID_MAX + 1u];
    uint16_t interface_major;
    uint16_t interface_minor;
    uint8_t registered;
} ha_module_route_t;

typedef struct ha_module_router {
    ha_module_route_t *routes;
    size_t capacity;
    ha_module_authorize_fn authorize;
    void *authorize_context;
    uint8_t initialized;
} ha_module_router_t;

/* Caller owns route storage for the router lifetime. APIs are owner-thread-only. */
HA_API ha_status_t ha_module_router_init(
    ha_module_router_t *router,
    ha_module_route_t *routes,
    size_t capacity,
    ha_module_authorize_fn authorize,
    void *authorize_context);

/* Registration is trusted-daemon-only; provider identity comes from the install registry. */
HA_API ha_status_t ha_module_router_register(
    ha_module_router_t *router,
    const ha_module_route_t *route);

/* Remove all routes belonging to a provider after its process/session is revoked. */
HA_API ha_status_t ha_module_router_unregister_provider(
    ha_module_router_t *router,
    const char *provider_app_id);

/*
 * Resolve only for an authenticated caller identity supplied by the session
 * layer. The caller's requested app ID is never accepted as an authority.
 * A route must match the requested major and have minor >= interface_minor_min.
 */
HA_API ha_status_t ha_module_router_resolve(
    ha_module_router_t *router,
    const char *authenticated_caller_app_id,
    const ha_module_call_t *call,
    ha_module_route_t *out_route);

#ifdef __cplusplus
}
#endif
#endif
