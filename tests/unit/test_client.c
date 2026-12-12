#include "hyperapps/client.h"
#include "hyperapps/haip.h"
#include <assert.h>
#include <string.h>

typedef struct fake_transport {
  uint64_t last_id;
  uint32_t sends;
  uint32_t cancels;
} fake_transport_t;

typedef struct callback_state {
  uint32_t calls;
  ha_status_t status;
  char response[32];
} callback_state_t;

static ha_status_t fake_send(void *user_data, uint64_t request_id,
                             const char *service_id, const char *method,
                             const char *params_json, size_t params_size) {
  fake_transport_t *transport = (fake_transport_t *)user_data;
  assert(strcmp(service_id, "filesystem") == 0);
  assert(strcmp(method, "stat") == 0 || strcmp(method, "read") == 0);
  assert(params_json != NULL && params_size > 0u);
  transport->last_id = request_id;
  transport->sends++;
  return HA_OK;
}

static ha_status_t fake_cancel(void *user_data, uint64_t request_id) {
  fake_transport_t *transport = (fake_transport_t *)user_data;
  assert(request_id == transport->last_id);
  transport->cancels++;
  return HA_OK;
}

static void on_response(void *user_data, uint64_t request_id,
                        ha_status_t status, const char *response_json,
                        size_t response_size) {
  callback_state_t *state = (callback_state_t *)user_data;
  assert(request_id != 0u);
  state->calls++;
  state->status = status;
  if (response_json != NULL && response_size < sizeof(state->response)) {
    memcpy(state->response, response_json, response_size);
    state->response[response_size] = '\0';
  }
}

int main(void) {
  ha_client_config_t config = HA_CLIENT_CONFIG_INIT;
  ha_client_t *client = NULL;
  fake_transport_t transport = {0u, 0u, 0u};
  callback_state_t first = {0u, HA_OK, {0}};
  callback_state_t second = {0u, HA_OK, {0}};
  uint64_t request_id = 0u;
  uint8_t header[HAIP_HEADER_SIZE];
  uint32_t decoded = 0u;
  config.transport_user_data = &transport;
  config.send_request = fake_send;
  config.cancel_request = fake_cancel;
  config.max_pending_requests = 2u;
  assert(ha_client_create(&config, &client) == HA_OK);
  assert(ha_client_request(client, "filesystem", "stat", "{}", 2u,
                           on_response, &first, &request_id) == HA_ERR_BAD_STATE);
  assert(ha_client_set_connected(client, 1) == HA_OK);
  assert(ha_client_request(client, "filesystem", "stat", "{}", 2u,
                           on_response, &first, &request_id) == HA_OK);
  assert(transport.sends == 1u && ha_client_pending_count(client) == 1u);
  assert(ha_client_deliver_response(client, request_id, HA_OK,
                                    "{\"size\":12}", 11u) == HA_OK);
  assert(first.calls == 1u && first.status == HA_OK);
  assert(strcmp(first.response, "{\"size\":12}") == 0);
  assert(ha_client_request(client, "filesystem", "read", "{}", 2u,
                           on_response, &second, &request_id) == HA_OK);
  assert(ha_client_cancel(client, request_id) == HA_OK);
  assert(second.calls == 1u && second.status == HA_ERR_CANCELLED);
  assert(transport.cancels == 1u);
  assert(ha_client_pending_count(client) == 0u);
  assert(haip_encode_header(12u, 1024u, header) == HA_OK);
  assert(haip_decode_header(header, 1024u, &decoded) == HA_OK && decoded == 12u);
  assert(haip_encode_header(2048u, 1024u, header) == HA_ERR_LIMIT);
  assert(ha_client_set_connected(client, 0) == HA_OK);
  ha_client_destroy(client);
  return 0;
}
