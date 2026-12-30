#include "hyperapps/module_pending.h"

#include <assert.h>
#include <string.h>

typedef struct test_state {
  unsigned completions;
  unsigned cancels;
  ha_status_t last_status;
  ha_module_request_id_t last_id;
} test_state_t;

static void complete(void *context, ha_module_request_id_t id,
                     const ha_module_result_t *result) {
  test_state_t *state = (test_state_t *)context;
  ++state->completions;
  state->last_status = result->status;
  state->last_id = id;
}

static void cancel_dispatch(void *context, const char *provider,
                            ha_module_request_id_t id) {
  test_state_t *state = (test_state_t *)context;
  assert(strcmp(provider, "org.example.provider") == 0);
  assert(id != 0u);
  ++state->cancels;
}

int main(void) {
  ha_module_pending_t pending;
  ha_module_pending_entry_t entries[4];
  test_state_t state;
  ha_module_result_t result;
  memset(&state, 0, sizeof(state));
  memset(&result, 0, sizeof(result));
  result.struct_size = (uint32_t)sizeof(result);
  result.status = HA_OK;
  assert(ha_module_pending_init(&pending, entries, 4u, cancel_dispatch,
                                &state) == HA_OK);
  assert(ha_module_pending_add(&pending, 1u, "org.example.client",
      "org.example.provider", 100u, complete, &state) == HA_OK);
  assert(ha_module_pending_add(&pending, 1u, "org.example.client",
      "org.example.provider", 100u, complete, &state) == HA_ERR_BUSY);
  assert(ha_module_pending_complete(&pending, 1u, &result) == HA_OK);
  assert(state.completions == 1u && state.last_status == HA_OK);

  /* Provider errors are valid completions too, not malformed results. */
  result.status = HA_ERR_PERMISSION;
  assert(ha_module_pending_add(&pending, 5u, "org.example.client",
      "org.example.provider", 0u, complete, &state) == HA_OK);
  assert(ha_module_pending_complete(&pending, 5u, &result) == HA_OK);
  assert(state.last_status == HA_ERR_PERMISSION);
  result.status = HA_OK;

  assert(ha_module_pending_add(&pending, 2u, "org.example.client",
      "org.example.provider", 100u, complete, &state) == HA_OK);
  assert(ha_module_pending_expire(&pending, 99u) == 0u);
  assert(ha_module_pending_expire(&pending, 100u) == 1u);
  assert(state.last_status == HA_ERR_TIMEOUT && state.cancels == 1u);

  assert(ha_module_pending_add(&pending, 3u, "org.example.client",
      "org.example.provider", 0u, complete, &state) == HA_OK);
  assert(ha_module_pending_cancel(&pending, 3u) == HA_OK);
  assert(state.last_status == HA_ERR_CANCELLED && state.cancels == 2u);

  assert(ha_module_pending_add(&pending, 4u, "org.example.client",
      "org.example.provider", 0u, complete, &state) == HA_OK);
  assert(ha_module_pending_provider_stopped(&pending,
      "org.example.provider") == 1u);
  assert(state.last_status == HA_ERR_DISCONNECTED);
  assert(ha_module_pending_complete(&pending, 4u, &result) == HA_ERR_NOT_FOUND);
  return 0;
}
