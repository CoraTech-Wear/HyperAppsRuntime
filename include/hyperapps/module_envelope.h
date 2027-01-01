#ifndef HYPERAPPS_MODULE_ENVELOPE_H
#define HYPERAPPS_MODULE_ENVELOPE_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/module_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HA_MODULE_ENVELOPE_V1_HEADER_SIZE 24u
#define HA_MODULE_ENVELOPE_V1_MAX_PAYLOAD (HA_MODULE_CALL_MAX_PAYLOAD + 4096u)

typedef enum ha_module_message_kind {
  HA_MODULE_MESSAGE_CALL = 1,
  HA_MODULE_MESSAGE_RESPONSE = 2,
  HA_MODULE_MESSAGE_CANCEL = 3,
  HA_MODULE_MESSAGE_EVENT = 4
} ha_module_message_kind_t;

typedef struct ha_module_envelope {
  uint8_t kind;
  uint8_t flags;
  uint64_t request_id;
  int32_t status;
  const uint8_t *payload;
  uint32_t payload_size;
} ha_module_envelope_t;

/* Wire v1: magic[4], version:u16, kind:u8, flags:u8, request_id:u64,
 * status:i32, payload_size:u32, payload. All integers are big-endian.
 * Payload is borrowed by decode and must outlive its consumer. */
ha_status_t ha_module_envelope_encode_v1(const ha_module_envelope_t *envelope,
    uint8_t *output, size_t output_capacity, size_t *out_size);
ha_status_t ha_module_envelope_decode_v1(const uint8_t *input, size_t input_size,
    ha_module_envelope_t *out_envelope);

#ifdef __cplusplus
}
#endif
#endif