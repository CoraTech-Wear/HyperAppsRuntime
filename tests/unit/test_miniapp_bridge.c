#include "hyperapps/miniapp_bridge.h"
#include <assert.h>
#include <string.h>

typedef struct fake_transport {
  uint64_t last_request_id;
  uint32_t sends;
  uint32_t cancels;
} fake_transport_t;

typedef struct completion_state {
  uint32_t calls;
  ha_status_t status;
  char result[32];
} completion_state_t;

static ha_status_t fake_send(void *user_data, uint64_t request_id,
                             const char *service_id, const char *method,
                             const char *params_json, size_t params_size) {
  fake_transport_t *transport = (fake_transport_t *)user_data;
  assert(strcmp(service_id, "runtime") == 0);
  assert(strcmp(method, "getStatus") == 0);
  assert(params_json != NULL && params_size == 2u);
  transport->last_request_id = request_id;
  transport->sends++;
  return HA_OK;
}

static ha_status_t fake_cancel(void *user_data, uint64_t request_id) {
  fake_transport_t *transport = (fake_transport_t *)user_data;
  assert(request_id == transport->last_request_id);
  transport->cancels++;
  return HA_OK;
}

static void on_complete(void *user_data, uint64_t request_id,
                        ha_status_t status, const char *result_json,
                        size_t result_size) {
  completion_state_t *state = (completion_state_t *)user_data;
  assert(request_id != 0u);
  state->calls++;
  state->status = status;
  if (result_json != NULL && result_size < sizeof(state->result)) {
    memcpy(state->result, result_json, result_size);
    state->result[result_size] = '\0';
  }
}

int main(void) {
  ha_miniapp_bridge_config_t config = HA_MINIAPP_BRIDGE_CONFIG_INIT;
  ha_miniapp_bridge_t *bridge = NULL;
  fake_transport_t transport = {0u, 0u, 0u};
  completion_state_t completion = {0u, HA_OK, {0}};
  uint64_t request_id = 0u;

  config.transport_user_data = &transport;
  config.send_request = fake_send;
  config.cancel_request = fake_cancel;
  config.max_json_bytes = 64u;

  assert(ha_miniapp_bridge_create(&config, &bridge) == HA_OK);
  assert(ha_miniapp_bridge_call(bridge, "runtime", "getStatus", "{}", 2u,
                                on_complete, &completion,
                                &request_id) == HA_ERR_BAD_STATE);
  assert(ha_miniapp_bridge_connect(bridge) == HA_OK);
  assert(ha_miniapp_bridge_call(bridge, "runtime", "getStatus", "{}", 2u,
                                on_complete, &completion,
                                &request_id) == HA_OK);
  assert(request_id != 0u && transport.sends == 1u);
  assert(ha_miniapp_bridge_pending_count(bridge) == 1u);
  assert(ha_miniapp_bridge_deliver(bridge, request_id, HA_OK,
                                   "{\"ok\":true}", 11u) == HA_OK);
  assert(completion.calls == 1u && completion.status == HA_OK);
  assert(strcmp(completion.result, "{\"ok\":true}") == 0);
  assert(ha_miniapp_bridge_call(bridge, "runtime", "getStatus", "{}", 2u,
                                on_complete, &completion,
                                &request_id) == HA_OK);
  assert(ha_miniapp_bridge_cancel(bridge, request_id) == HA_OK);
  assert(transport.cancels == 1u);
  assert(completion.calls == 2u && completion.status == HA_ERR_CANCELLED);
  {
    char oversized[65];
    memset(oversized, 'x', sizeof(oversized));
    assert(ha_miniapp_bridge_call(bridge, "runtime", "getStatus",
                                  oversized, sizeof(oversized),
                                  on_complete, &completion,
                                  &request_id) == HA_ERR_LIMIT);
  }
  assert(ha_miniapp_bridge_call(bridge, "runtime", "getStatus", "{}", 2u,
                                on_complete, &completion,
                                &request_id) == HA_OK);
  assert(ha_miniapp_bridge_disconnect(bridge) == HA_OK);
  assert(completion.calls == 3u &&
         completion.status == HA_ERR_DISCONNECTED);
  assert(ha_miniapp_bridge_pending_count(bridge) == 0u);
  assert(ha_miniapp_bridge_max_json_bytes(bridge) == 64u);
  ha_miniapp_bridge_destroy(bridge);
  return 0;
}
