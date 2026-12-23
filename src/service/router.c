#include "hyperapps/router.h"

#include <string.h>

static int router_valid_identifier(const char *value, size_t maximum) {
    size_t i;
    if (value == NULL || value[0] == '\\0') {
        return 0;
    }
    for (i = 0u; i <= maximum && value[i] != '\\0'; ++i) {
        unsigned char ch = (unsigned char)value[i];
        if (!((ch >= (unsigned char)'a' && ch <= (unsigned char)'z') ||
              (ch >= (unsigned char)'A' && ch <= (unsigned char)'Z') ||
              (ch >= (unsigned char)'0' && ch <= (unsigned char)'9') ||
              ch == (unsigned char)'_' || ch == (unsigned char)'.' ||
              ch == (unsigned char)'-')) {
            return 0;
        }
    }
    return i > 0u && i <= maximum;
}

ha_status_t ha_service_router_init(
    ha_service_router_t *router,
    ha_service_manager_t *manager,
    ha_service_authorize_fn authorize,
    void *authorize_context) {
    if (router == NULL || manager == NULL || manager->initialized == 0u ||
        authorize == NULL) {
        return HA_ERR_INVALID_ARGUMENT;
    }
    memset(router, 0, sizeof(*router));
    router->manager = manager;
    router->authorize = authorize;
    router->authorize_context = authorize_context;
    router->initialized = 1u;
    return HA_OK;
}

ha_status_t ha_service_router_dispatch(
    ha_service_router_t *router,
    const char *authenticated_app_id,
    const char *service_id,
    const char *method,
    const char *request_json,
    size_t request_size,
    uint64_t now_ms,
    char *response_json,
    size_t response_capacity,
    size_t *out_response_size) {
    ha_service_ref_t service_ref;
    ha_status_t status;
    ha_status_t release_status;

    if (router == NULL || router->initialized == 0u ||
        router->manager == NULL || authenticated_app_id == NULL ||
        service_id == NULL || method == NULL || request_json == NULL ||
        response_json == NULL || response_capacity == 0u ||
        out_response_size == NULL ||
        !router_valid_identifier(authenticated_app_id, HA_SERVICE_APP_ID_MAX) ||
        !router_valid_identifier(service_id, HA_SERVICE_ID_MAX) ||
        !router_valid_identifier(method, HA_SERVICE_ID_MAX)) {
        return HA_ERR_INVALID_ARGUMENT;
    }

    *out_response_size = 0u;
    status = router->authorize(router->authorize_context,
                               authenticated_app_id, service_id, method);
    if (status != HA_OK) {
        return status;
    }

    status = ha_service_acquire(router->manager, service_id, now_ms, &service_ref);
    if (status != HA_OK) {
        return status;
    }

    status = ha_service_invoke(router->manager, service_ref,
                               authenticated_app_id, method,
                               request_json, request_size,
                               response_json, response_capacity,
                               out_response_size);
    release_status = ha_service_release(router->manager, service_ref, now_ms);
    if (status == HA_OK && release_status != HA_OK) {
        *out_response_size = 0u;
        return release_status;
    }
    if (status != HA_OK) {
        *out_response_size = 0u;
    }
    return status;
}
