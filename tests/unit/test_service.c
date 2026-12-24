#include "hyperapps/service.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct test_state {
  unsigned starts;
  unsigned stops;
  unsigned calls;
  int fail_stop;
} test_state_t;

static ha_status_t start_service(void *context, void **out_instance) {
  test_state_t *state = (test_state_t *)context;
  state->starts++;
  *out_instance = state;
  return HA_OK;
}
static ha_status_t stop_service(void *context, void *instance) {
  test_state_t *state = (test_state_t *)context;
  assert(instance == state);
  if (state->fail_stop != 0) return HA_ERR_IO;
  state->stops++;
  return HA_OK;
}
static ha_status_t invoke_service(void *context, void *instance,
                                  const char *caller_app_id, const char *method,
                                  const char *request_json, size_t request_size,
                                  char *response_json, size_t response_capacity,
                                  size_t *out_response_size) {
  test_state_t *state = (test_state_t *)context;
  const char response[] = "{\"shared\":true}";
  assert(instance == state);
  assert(strcmp(caller_app_id, "reader.app") == 0);
  assert(strcmp(method, "status") == 0);
  assert(request_size == 2u && memcmp(request_json, "{}", 2u) == 0);
  assert(response_capacity >= sizeof(response));
  memcpy(response_json, response, sizeof(response));
  *out_response_size = sizeof(response) - 1u;
  state->calls++;
  return HA_OK;
}

int main(void) {
  ha_service_manager_t manager;
  ha_service_entry_t entries[2];
  ha_service_descriptor_t descriptor;
  test_state_t state = {0u, 0u, 0u, 0};
  ha_service_ref_t first;
  ha_service_ref_t second;
  char response[64];
  size_t response_size = 0u;
  size_t stopped = 0u;

  memset(&descriptor, 0, sizeof(descriptor));
  descriptor.struct_size = (uint32_t)sizeof(descriptor);
  (void)strcpy(descriptor.service_id, "filesystem");
  descriptor.api_major = 1u;
  descriptor.execution = HA_SERVICE_EXEC_PROCESS;
  descriptor.idle_timeout_ms = 100u;
  descriptor.start = start_service;
  descriptor.stop = stop_service;
  descriptor.invoke = invoke_service;
  descriptor.context = &state;

  assert(ha_service_manager_init(&manager, entries, 2u) == HA_OK);
  assert(ha_service_manager_init(&manager, entries,
      SIZE_MAX / sizeof(entries[0]) + 1u) == HA_ERR_INVALID_ARGUMENT);
  assert(ha_service_register(&manager, &descriptor) == HA_OK);
  assert(ha_service_register(&manager, &descriptor) == HA_ERR_BUSY);
  assert(ha_service_acquire(&manager, "filesystem", 1000u, &first) == HA_OK);
  assert(ha_service_acquire(&manager, "filesystem", 1001u, &second) == HA_OK);
  assert(first.slot_index == second.slot_index && first.generation == second.generation);
  assert(state.starts == 1u);
  assert(ha_service_invoke(&manager, first, "reader.app", "status", "{}",
                           2u, response, sizeof(response), &response_size) == HA_OK);
  assert(response_size == strlen("{\"shared\":true}"));
  assert(state.calls == 1u);
  assert(ha_service_release(&manager, first, 1100u) == HA_OK);
  assert(ha_service_collect_idle(&manager, 1199u, &stopped) == HA_OK && stopped == 0u);
  assert(ha_service_unregister(&manager, "filesystem") == HA_ERR_BUSY);
  assert(ha_service_release(&manager, second, 1200u) == HA_OK);
  assert(ha_service_collect_idle(&manager, 1299u, &stopped) == HA_OK && stopped == 0u);
  state.fail_stop = 1;
  assert(ha_service_collect_idle(&manager, 1300u, &stopped) == HA_ERR_IO && stopped == 0u);
  state.fail_stop = 0;
  assert(ha_service_collect_idle(&manager, 1399u, &stopped) == HA_OK && stopped == 0u);
  assert(ha_service_collect_idle(&manager, 1400u, &stopped) == HA_OK && stopped == 1u);
  assert(state.stops == 1u);
  assert(ha_service_unregister(&manager, "filesystem") == HA_OK);
  assert(ha_service_release(&manager, first, 1500u) == HA_ERR_NOT_FOUND);
  puts("Runtime service manager tests passed");
  return 0;
}
