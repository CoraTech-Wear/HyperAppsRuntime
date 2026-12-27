#ifndef HYPERAPPS_MODULE_CODEC_H
#define HYPERAPPS_MODULE_CODEC_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/module_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Stable Module ABI value codec v1.
 *
 * Wire integers are big-endian. Each value is encoded as:
 *   type:u8 | payload_length:u32 | payload:length bytes
 * The stream starts with value_count:u16. No C struct layout or pointer is
 * transmitted. Decoded UTF-8/byte payloads borrow from the input buffer.
 */
#define HA_MODULE_CODEC_V1_HEADER_SIZE 2u
#define HA_MODULE_CODEC_V1_VALUE_HEADER_SIZE 5u
#define HA_MODULE_CODEC_V1_MAX_ENCODED_SIZE \
  (HA_MODULE_CALL_MAX_PAYLOAD + HA_MODULE_VALUE_MAX_COUNT * \
   HA_MODULE_CODEC_V1_VALUE_HEADER_SIZE + HA_MODULE_CODEC_V1_HEADER_SIZE)

ha_status_t ha_module_values_encode_v1(
    const ha_module_value_t *values, uint32_t value_count,
    uint8_t *output, size_t output_capacity, size_t *out_size);

ha_status_t ha_module_values_decode_v1(
    const uint8_t *input, size_t input_size,
    ha_module_value_t *values, uint32_t value_capacity,
    uint32_t *out_value_count);

#ifdef __cplusplus
}
#endif
#endif
