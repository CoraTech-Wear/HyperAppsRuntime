#include "hyperapps/router.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct router_test_state {
    unsigned starts;
    unsigned stops;
    unsigned calls;
    unsigned authorizations;
    int allow;
} router_test_state_t;

static ha_status_t test_start(void *context, void **out_instance) {
    router_test_state_t *state = (router_test_state_t *)context;
    state->starts++;
    *out_instance = state;
    return HA_OK;
}

static ha_status_t test_stop(void *context, void *instance) {
    router_test_state_t *state = (router_test_state_t *)context;
    assert(instance == state);
    state->stops++;
    return HA_OK;
}

static ha_status_t test_invoke(void *context, void *instance,
                               const char *caller_app_id, const char *method,
                               const char *request_json, size_t request_size,
                               char *response_json, size_t response_capacity,
                               size_t *out_response_size) {
    router_test_state_t *state = (router_test_state_t *)context;
    static const char response[] = "{\"ok\":true}";
    assert(instance == state);
    assert(strcmp(caller_app_id, "org.example.reader") == 0);
    assert(strcmp(method, "stat") == 0);
    assert(request_size == 2u && memcmp(request_json, "{}", 2u) == 0);
    assert(response_capacity >= sizeof(response));
    memcpy(response_json, response, sizeof(response));
    *out_response_size = sizeof(response) - 1u;
    state->calls++;
    return HA_OK;
}

static ha_status_t test_authorize(void *context, const char *app_id,
                                  const char *service_id, const char *method) {
    router_test_state_t *state = (router_test_state_t *)context;
    assert(strcmp(app_id, "org.example.reader") == 0);
    assert(strcmp(service_id, "runtime.files") == 0);
    assert(strcmp(method, "stat") == 0);
    state->authorizations++;
    return state->allow != 0 ? HA_OK : HA_ERR_PERMISSION;
}

int main(void) {
    ha_service_manager_t manager;
    ha_service_entry_t entries[2];
    ha_service_descriptor_t descriptor;
    ha_service_router_t router;
    router_test_state_t state = {0u, 0u, 0u, 0u, 0};
    char response[32];
    size_t response_size = 99u;

    memset(&descriptor, 0, sizeof(descriptor));
    descriptor.struct_size = (uint32_t)sizeof(descriptor);
    (void)strcpy(descriptor.service_id, "runtime.files");
    descriptor.api_major = 1u;
    descriptor.execution = HA_SERVICE_EXEC_RESIDENT;
    descriptor.idle_timeout_ms = 0u;
    descriptor.start = test_start;
    descriptor.stop = test_stop;
    descriptor.invoke = test_invoke;
    descriptor.context = &state;

    assert(ha_service_manager_init(&manager, entries, 2u) == HA_OK);
    assert(ha_service_register(&manager, &descriptor) == HA_OK);
    assert(ha_service_router_init(&router, &manager, test_authorize, &state) == HA_OK);

    assert(ha_service_router_dispatch(&router, "org.example.reader",
        "runtime.files", "stat", "{}", 2u, 10u,
        response, sizeof(response), &response_size) == HA_ERR_PERMISSION);
    assert(response_size == 0u);
    assert(state.authorizations == 1u);
    assert(state.starts == 0u);
    assert(state.calls == 0u);

    state.allow = 1;
    assert(ha_service_router_dispatch(&router, "org.example.reader",
        "runtime.files", "stat", "{}", 2u, 20u,
        response, sizeof(response), &response_size) == HA_OK);
    assert(response_size == strlen("{\"ok\":true}"));
    assert(strcmp(response, "{\"ok\":true}") == 0);
    assert(state.authorizations == 2u);
    assert(state.starts == 1u);
    assert(state.calls == 1u);

    assert(ha_service_collect_idle(&manager, 20u, &response_size) == HA_OK);
    assert(state.stops == 1u);
    puts("Runtime service router tests passed");
    return 0;
}
