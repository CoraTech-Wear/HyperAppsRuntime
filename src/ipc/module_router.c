#include "hyperapps/module_router.h"

#include <string.h>

static int valid_component(const char *value, size_t maximum) {
  size_t i;
  if (value == NULL || value[0] == '\0') return 0;
  for (i = 0u; i <= maximum && value[i] != '\0'; ++i) {
    unsigned char ch = (unsigned char)value[i];
    if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
          (ch >= '0' && ch <= '9') || ch == '_' || ch == '-' || ch == '.'))
      return 0;
  }
  return i > 0u && i <= maximum;
}

/* Registered identifiers are fixed-size, validated NUL-terminated strings.
 * Requested identifiers are length-delimited and need not be NUL-terminated.
 */
static int identifier_matches(const char *registered, const char *requested,
                              uint32_t requested_size) {
  size_t registered_size = strlen(registered);
  return registered_size == (size_t)requested_size &&
      memcmp(registered, requested, registered_size) == 0;
}

static int route_valid(const ha_module_route_t *route) {
  return route != NULL &&
      valid_component(route->provider_app_id, HA_MODULE_PROVIDER_ID_MAX) &&
      valid_component(route->interface_id, HA_MODULE_INTERFACE_ID_MAX) &&
      valid_component(route->method_id, HA_MODULE_METHOD_ID_MAX) &&
      route->interface_major != 0u && route->registered == 1u;
}

ha_status_t ha_module_router_init(
    ha_module_router_t *router, ha_module_route_t *routes, size_t capacity,
    ha_module_authorize_fn authorize, void *authorize_context) {
  if (router == NULL || routes == NULL || capacity == 0u ||
      capacity > HA_MODULE_ROUTER_MAX_ROUTES || authorize == NULL)
    return HA_ERR_INVALID_ARGUMENT;
  memset(router, 0, sizeof(*router));
  memset(routes, 0, capacity * sizeof(*routes));
  router->routes = routes;
  router->capacity = capacity;
  router->authorize = authorize;
  router->authorize_context = authorize_context;
  router->initialized = 1u;
  return HA_OK;
}

ha_status_t ha_module_router_register(
    ha_module_router_t *router, const ha_module_route_t *route) {
  size_t i;
  size_t free_slot = router != NULL ? router->capacity : 0u;
  if (router == NULL || router->initialized == 0u || !route_valid(route))
    return HA_ERR_INVALID_ARGUMENT;
  for (i = 0u; i < router->capacity; ++i) {
    const ha_module_route_t *existing = &router->routes[i];
    if (existing->registered == 0u) {
      if (free_slot == router->capacity) free_slot = i;
      continue;
    }
    if (existing->interface_major == route->interface_major &&
        strcmp(existing->provider_app_id, route->provider_app_id) == 0 &&
        strcmp(existing->interface_id, route->interface_id) == 0 &&
        strcmp(existing->method_id, route->method_id) == 0) {
      return HA_ERR_BUSY;
    }
  }
  if (free_slot == router->capacity) return HA_ERR_LIMIT;
  router->routes[free_slot] = *route;
  router->routes[free_slot].provider_app_id[HA_MODULE_PROVIDER_ID_MAX] = '\0';
  router->routes[free_slot].interface_id[HA_MODULE_INTERFACE_ID_MAX] = '\0';
  router->routes[free_slot].method_id[HA_MODULE_METHOD_ID_MAX] = '\0';
  return HA_OK;
}

ha_status_t ha_module_router_unregister_provider(
    ha_module_router_t *router, const char *provider_app_id) {
  size_t i;
  size_t removed = 0u;
  if (router == NULL || router->initialized == 0u ||
      !valid_component(provider_app_id, HA_MODULE_PROVIDER_ID_MAX))
    return HA_ERR_INVALID_ARGUMENT;
  for (i = 0u; i < router->capacity; ++i) {
    if (router->routes[i].registered != 0u &&
        strcmp(router->routes[i].provider_app_id, provider_app_id) == 0) {
      memset(&router->routes[i], 0, sizeof(router->routes[i]));
      ++removed;
    }
  }
  return removed != 0u ? HA_OK : HA_ERR_NOT_FOUND;
}

ha_status_t ha_module_router_resolve(
    ha_module_router_t *router, const char *authenticated_caller_app_id,
    const ha_module_call_t *call, ha_module_route_t *out_route) {
  size_t i;
  const ha_module_route_t *best = NULL;
  ha_status_t status;
  if (out_route == NULL) return HA_ERR_INVALID_ARGUMENT;
  memset(out_route, 0, sizeof(*out_route));
  if (router == NULL || router->initialized == 0u ||
      !valid_component(authenticated_caller_app_id, HA_MODULE_PROVIDER_ID_MAX) ||
      call == NULL)
    return HA_ERR_INVALID_ARGUMENT;
  status = ha_module_call_validate(call);
  if (status != HA_OK) return status;

  for (i = 0u; i < router->capacity; ++i) {
    const ha_module_route_t *candidate = &router->routes[i];
    if (candidate->registered == 0u ||
        candidate->interface_major != call->interface_major ||
        candidate->interface_minor < call->interface_minor_min ||
        !identifier_matches(candidate->interface_id, call->interface_id,
                            call->interface_id_size) ||
        !identifier_matches(candidate->method_id, call->method_id,
                            call->method_id_size))
      continue;
    if (best == NULL || candidate->interface_minor > best->interface_minor) {
      best = candidate;
      continue;
    }
    /*
     * Two providers offering the same best compatible interface version are
     * ambiguous. Do not make provider selection depend on registration order.
     * A future manifest dependency binding may select a provider explicitly.
     */
    if (candidate->interface_minor == best->interface_minor &&
        strcmp(candidate->provider_app_id, best->provider_app_id) != 0)
      return HA_ERR_BUSY;
  }
  if (best == NULL) return HA_ERR_NOT_FOUND;
  status = router->authorize(router->authorize_context,
      authenticated_caller_app_id, best->provider_app_id,
      best->interface_id, best->method_id);
  if (status != HA_OK) return status;
  *out_route = *best;
  return HA_OK;
}
