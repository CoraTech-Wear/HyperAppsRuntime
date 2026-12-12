#ifndef HYPERAPPS_HAIP_H
#define HYPERAPPS_HAIP_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HAIP_HEADER_SIZE 4u
#define HAIP_DEFAULT_MAX_FRAME_SIZE (1024u * 1024u)

/*
 * HAIP v0.1 framing: a four-byte unsigned big-endian payload length,
 * followed by exactly that many UTF-8 JSON bytes. The header does not
 * include its own four bytes. This layer deliberately does not parse JSON.
 */
HA_API ha_status_t haip_encode_header(uint32_t payload_size,
                                      uint32_t max_frame_size,
                                      uint8_t out_header[HAIP_HEADER_SIZE]);
HA_API ha_status_t haip_decode_header(const uint8_t header[HAIP_HEADER_SIZE],
                                      uint32_t max_frame_size,
                                      uint32_t *out_payload_size);

#ifdef __cplusplus
}
#endif
#endif
