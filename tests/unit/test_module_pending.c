#include "hyperapps/module_pending.h"

#include <assert.h>
#include <string.h>

typedef struct test_state {
  unsigned completions;
  unsigned cancels;
  ha_status_t last_status;
  ha_module_request_id_t last_caller_id;
  ha_module_request_id_t last_runtime_id;
  uint64_t last_provider_session;
} test_state_t;

static void complete(void *context, ha_module_request_id_t id,
                     const ha_module_result_t *result) {
  test_state_t *state = (test_state_t *)context;
  ++state->completions;
  state->last_status = result->status;
  state->last_caller_id = id;
}

static void cancel_dispatch(void *context, const char *provider,
                            uint64_t provider_session,
                            ha_module_request_id_t runtime_id) {
  test_state_t *state = (test_state_t *)context;
  assert(strcmp(provider, "org.example.provider") == 0);
  assert(provider_session != 0u);
  assert(runtime_id != 0u);
  ++state->cancels;
  state->last_provider_session = provider_session;
  state->last_runtime_id = runtime_id;
}

int main(void) {
  ha_module_pending_t pending;
  ha_module_pending_entry_t entries[4];
  test_state_t state;
  ha_module_result_t result;
  ha_module_request_id_t allocated_id;
  memset(&state, 0, sizeof(state));
  memset(&result, 0, sizeof(result));
  result.struct_size = (uint32_t)sizeof(result);
  result.status = HA_OK;

  assert(ha_module_pending_init(&pending, entries, 4u, cancel_dispatch,
                                &state) == HA_OK);
  assert(ha_module_pending_allocate_id(&pending, &allocated_id) == HA_OK);
  assert(allocated_id == 1u);
  assert(ha_module_pending_allocate_id(&pending, &allocated_id) == HA_OK);
  assert(allocated_id == 2u);

  /* Correlation is Runtime-wide; client request IDs are session-scoped. */
  pending.next_runtime_request_id = 100u;
  assert(ha_module_pending_add(&pending, 100u, 11u, 1u, 22u,
      "org.example.client", "org.example.provider", 0u, complete, &state) == HA_OK);
  assert(ha_module_pending_allocate_id(&pending, &allocated_id) == HA_OK);
  assert(allocated_id == 101u);
  assert(ha_module_pending_add(&pending, 100u, 12u, 1u, 23u,
      "org.example.client", "org.example.provider", 0u, complete, &state) == HA_ERR_BUSY);
  assert(ha_module_pending_add(&pending, 101u, 11u, 1u, 22u,
      "org.example.client", "org.example.provider", 0u, complete, &state) == HA_ERR_BUSY);

  /* A different provider session cannot complete this request. */
  assert(ha_module_pending_complete(&pending, 23u, 100u, &result) == HA_ERR_PERMISSION);
  assert(state.completions == 0u);
  assert(ha_module_pending_complete(&pending, 22u, 100u, &result) == HA_OK);
  assert(state.completions == 1u && state.last_status == HA_OK);
  assert(state.last_caller_id == 1u);

  /* Provider errors are valid completions too, not malformed results. */
  result.status = HA_ERR_PERMISSION;
  assert(ha_module_pending_add(&pending, 105u, 11u, 5u, 22u,
      "org.example.client", "org.example.provider", 0u, complete, &state) == HA_OK);
  assert(ha_module_pending_complete(&pending, 22u, 105u, &result) == HA_OK);
  assert(state.last_status == HA_ERR_PERMISSION && state.last_caller_id == 5u);
  result.status = HA_OK;

  assert(ha_module_pending_add(&pending, 102u, 11u, 2u, 22u,
      "org.example.client", "org.example.provider", 100u, complete, &state) == HA_OK);
  assert(ha_module_pending_expire(&pending, 99u) == 0u);
  assert(ha_module_pending_expire(&pending, 100u) == 1u);
  assert(state.last_status == HA_ERR_TIMEOUT && state.last_caller_id == 2u);
  assert(state.cancels == 1u && state.last_runtime_id == 102u);
  assert(state.last_provider_session == 22u);

  assert(ha_module_pending_add(&pending, 103u, 12u, 3u, 23u,
      "org.example.client", "org.example.provider", 0u, complete, &state) == HA_OK);
  assert(ha_module_pending_cancel(&pending, 12u, 3u) == HA_OK);
  assert(state.last_status == HA_ERR_CANCELLED && state.last_caller_id == 3u);
  assert(state.cancels == 2u && state.last_runtime_id == 103u);
  assert(ha_module_pending_cancel(&pending, 12u, 3u) == HA_ERR_NOT_FOUND);

  /* Caller disconnect cancels provider work without calling dead client state. */
  {
    unsigned before = state.completions;
    assert(ha_module_pending_add(&pending, 104u, 13u, 4u, 24u,
        "org.example.client", "org.example.provider", 0u, complete, &state) == HA_OK);
    assert(ha_module_pending_caller_stopped(&pending, 13u) == 1u);
    assert(state.completions == before);
    assert(state.cancels == 3u && state.last_runtime_id == 104u);
    assert(state.last_provider_session == 24u);
  }

  /* Provider teardown is scoped to the exact authenticated session. */
  assert(ha_module_pending_add(&pending, 106u, 14u, 6u, 25u,
      "org.example.client", "org.example.provider", 0u, complete, &state) == HA_OK);
  assert(ha_module_pending_add(&pending, 107u, 15u, 7u, 26u,
      "org.example.client", "org.example.provider", 0u, complete, &state) == HA_OK);
  assert(ha_module_pending_provider_stopped(&pending,
      "org.example.provider", 25u) == 1u);
  assert(state.last_status == HA_ERR_DISCONNECTED && state.last_caller_id == 6u);
  assert(ha_module_pending_complete(&pending, 25u, 106u, &result) == HA_ERR_NOT_FOUND);
  assert(ha_module_pending_provider_stopped(&pending,
      "org.example.provider", 26u) == 1u);
  assert(state.last_caller_id == 7u);
  return 0;
}
