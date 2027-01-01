#include "hyperapps/module_haip_adapter.h"

#include <assert.h>
#include <string.h>

int main(void) {
  uint8_t wire[128], decoded_wire[128];
  char data_json[256], json[512];
  size_t wire_size = 0u, json_size = 0u;
  size_t valid_data_size;
  const char *valid_data;
  ha_module_envelope_t env, decoded;
  haip_message_t msg;
  static const uint8_t payload[] = {0x00u, 0x7fu, 0xffu, 0x42u};
  static const char malformed_base64[] = "\"AAAA====\"";
  uint8_t tiny_storage[8];

  memset(&env, 0, sizeof(env));
  env.kind = HA_MODULE_MESSAGE_CALL;
  env.request_id = 77u;
  env.payload = payload;
  env.payload_size = sizeof(payload);
  assert(ha_module_envelope_encode_v1(&env, wire, sizeof(wire), &wire_size) == HA_OK);
  assert(ha_module_haip_encode(wire, wire_size, 9u, "fs.v1", "read",
      data_json, sizeof(data_json), json, sizeof(json), &json_size) == HA_OK);
  assert(haip_message_decode(json, json_size, &msg) == HA_OK);
  assert(msg.type == HAIP_MSG_REQUEST && msg.request_id == 77u);
  assert(msg.session_id == 9u && strcmp(msg.service_id, "fs.v1") == 0);
  assert(strcmp(msg.method, "read") == 0);
  valid_data = msg.data_json;
  valid_data_size = msg.data_json_size;
  assert(ha_module_haip_decode(&msg, decoded_wire, sizeof(decoded_wire), &decoded) == HA_OK);
  assert(decoded.kind == HA_MODULE_MESSAGE_CALL && decoded.request_id == 77u);
  assert(decoded.payload_size == sizeof(payload));
  assert(memcmp(decoded.payload, payload, sizeof(payload)) == 0);

  msg.request_id++;
  assert(ha_module_haip_decode(&msg, decoded_wire, sizeof(decoded_wire), &decoded) ==
         HA_ERR_ABI_MISMATCH);
  msg.request_id--;
  msg.type = HAIP_MSG_EVENT;
  assert(ha_module_haip_decode(&msg, decoded_wire, sizeof(decoded_wire), &decoded) ==
         HA_ERR_ABI_MISMATCH);
  msg.type = HAIP_MSG_REQUEST;
  msg.data_json = malformed_base64;
  msg.data_json_size = sizeof(malformed_base64) - 1u;
  assert(ha_module_haip_decode(&msg, decoded_wire, sizeof(decoded_wire), &decoded) ==
         HA_ERR_INVALID_ARGUMENT);
  msg.data_json = valid_data;
  msg.data_json_size = valid_data_size;
  assert(ha_module_haip_decode(&msg, tiny_storage, sizeof(tiny_storage), &decoded) ==
         HA_ERR_LIMIT);

  /* RESPONSE frames must not smuggle provider-routing metadata. */
  memset(&env, 0, sizeof(env));
  env.kind = HA_MODULE_MESSAGE_RESPONSE;
  env.request_id = 88u;
  assert(ha_module_envelope_encode_v1(&env, wire, sizeof(wire), &wire_size) == HA_OK);
  assert(ha_module_haip_encode(wire, wire_size, 9u, NULL, NULL,
      data_json, sizeof(data_json), json, sizeof(json), &json_size) == HA_OK);
  assert(haip_message_decode(json, json_size, &msg) == HA_OK);
  assert(msg.type == HAIP_MSG_RESPONSE && msg.service_id[0] == '\0' &&
         msg.method[0] == '\0');
  assert(ha_module_haip_decode(&msg, decoded_wire, sizeof(decoded_wire), &decoded) == HA_OK);
  strcpy(msg.service_id, "unexpected");
  assert(ha_module_haip_decode(&msg, decoded_wire, sizeof(decoded_wire), &decoded) ==
         HA_ERR_INVALID_ARGUMENT);
  msg.service_id[0] = '\0';
  strcpy(msg.method, "unexpected");
  assert(ha_module_haip_decode(&msg, decoded_wire, sizeof(decoded_wire), &decoded) ==
         HA_ERR_INVALID_ARGUMENT);
  return 0;
}
