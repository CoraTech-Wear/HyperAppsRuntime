#include "hyperapps/module_envelope.h"

#include <assert.h>
#include <string.h>

int main(void) {
  uint8_t wire[64];
  size_t used = 0u;
  ha_module_envelope_t sent, received;
  static const uint8_t payload[] = {0x10u, 0x20u, 0x30u};

  memset(&sent, 0, sizeof(sent));
  sent.kind = HA_MODULE_MESSAGE_CALL;
  sent.request_id = 42u;
  sent.payload = payload;
  sent.payload_size = sizeof(payload);
  assert(ha_module_envelope_encode_v1(&sent, wire, sizeof(wire), &used) == HA_OK);
  assert(used == HA_MODULE_ENVELOPE_V1_HEADER_SIZE + sizeof(payload));
  assert(ha_module_envelope_decode_v1(wire, used, &received) == HA_OK);
  assert(received.kind == HA_MODULE_MESSAGE_CALL && received.request_id == 42u);
  assert(received.payload_size == sizeof(payload));
  assert(memcmp(received.payload, payload, sizeof(payload)) == 0);
  assert(ha_module_envelope_decode_v1(wire, used - 1u, &received) ==
         HA_ERR_INVALID_ARGUMENT);

  /* Error statuses must survive the wire round-trip exactly. */
  sent.kind = HA_MODULE_MESSAGE_RESPONSE;
  sent.status = HA_ERR_PERMISSION;
  assert(ha_module_envelope_encode_v1(&sent, wire, sizeof(wire), &used) == HA_OK);
  assert(ha_module_envelope_decode_v1(wire, used, &received) == HA_OK);
  assert(received.status == HA_ERR_PERMISSION);

  /* Unknown flags, statuses, and invalid per-kind fields fail closed. */
  wire[7] = 1u;
  assert(ha_module_envelope_decode_v1(wire, used, &received) ==
         HA_ERR_INVALID_ARGUMENT);
  sent.flags = 1u;
  assert(ha_module_envelope_encode_v1(&sent, wire, sizeof(wire), &used) ==
         HA_ERR_INVALID_ARGUMENT);
  sent.flags = 0u;
  sent.status = 12345;
  assert(ha_module_envelope_encode_v1(&sent, wire, sizeof(wire), &used) ==
         HA_ERR_INVALID_ARGUMENT);
  sent.status = HA_OK;
  sent.kind = HA_MODULE_MESSAGE_CANCEL;
  assert(ha_module_envelope_encode_v1(&sent, wire, sizeof(wire), &used) ==
         HA_ERR_INVALID_ARGUMENT);
  sent.payload = NULL;
  sent.payload_size = 0u;
  assert(ha_module_envelope_encode_v1(&sent, wire, sizeof(wire), &used) == HA_OK);
  assert(ha_module_envelope_decode_v1(wire, used, &received) == HA_OK);
  assert(received.payload == NULL && received.payload_size == 0u);
  return 0;
}
