#include "hyperapps/haip.h"

ha_status_t haip_encode_header(uint32_t payload_size,
                               uint32_t max_frame_size,
                               uint8_t out_header[HAIP_HEADER_SIZE]) {
  if (out_header == NULL || max_frame_size == 0u) return HA_ERR_INVALID_ARGUMENT;
  if (payload_size == 0u || payload_size > max_frame_size) return HA_ERR_LIMIT;
  out_header[0] = (uint8_t)((payload_size >> 24) & 0xffu);
  out_header[1] = (uint8_t)((payload_size >> 16) & 0xffu);
  out_header[2] = (uint8_t)((payload_size >> 8) & 0xffu);
  out_header[3] = (uint8_t)(payload_size & 0xffu);
  return HA_OK;
}

ha_status_t haip_decode_header(const uint8_t header[HAIP_HEADER_SIZE],
                               uint32_t max_frame_size,
                               uint32_t *out_payload_size) {
  uint32_t size;
  if (header == NULL || out_payload_size == NULL || max_frame_size == 0u) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  size = ((uint32_t)header[0] << 24) |
         ((uint32_t)header[1] << 16) |
         ((uint32_t)header[2] << 8) |
         (uint32_t)header[3];
  if (size == 0u || size > max_frame_size) return HA_ERR_LIMIT;
  *out_payload_size = size;
  return HA_OK;
}
