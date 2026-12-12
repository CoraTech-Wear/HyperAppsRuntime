#ifndef HYPERAPPS_HAIP_UNIX_H
#define HYPERAPPS_HAIP_UNIX_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/haip.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Linux Unix-domain stream transport primitives.
 *
 * These helpers do not create/connect sockets, own file descriptors, spawn
 * threads, poll, or allocate memory. The caller owns the socket and must set
 * it nonblocking. A tx payload remains borrowed until haip_unix_tx_flush()
 * returns HA_OK. An rx buffer is caller-owned and reused for each frame.
 */

typedef struct haip_unix_peer_credentials {
  int32_t pid;
  uint32_t uid;
  uint32_t gid;
} haip_unix_peer_credentials_t;

/* Retrieve kernel-authenticated credentials for a connected AF_UNIX peer. */
HA_API ha_status_t haip_unix_get_peer_credentials(int fd,
                                                   haip_unix_peer_credentials_t *out_credentials);

typedef struct haip_unix_tx {
  uint8_t header[HAIP_HEADER_SIZE];
  const uint8_t *payload;
  size_t payload_size;
  size_t bytes_sent;
} haip_unix_tx_t;

typedef struct haip_unix_rx {
  uint8_t header[HAIP_HEADER_SIZE];
  uint32_t header_used;
  uint32_t payload_size;
  size_t payload_used;
  uint32_t max_frame_size;
  uint8_t *payload;
  size_t payload_capacity;
} haip_unix_rx_t;

/* Set O_NONBLOCK while preserving the descriptor's other status flags. */
HA_API ha_status_t haip_unix_set_nonblocking(int fd);

/* Initialize one outbound frame. No payload copy or allocation is performed. */
HA_API ha_status_t haip_unix_tx_init(haip_unix_tx_t *tx,
                                     const void *payload,
                                     size_t payload_size,
                                     uint32_t max_frame_size);

/*
 * Continue writing the current frame.
 * HA_OK means the complete frame was written.
 * HA_ERR_BUSY means the socket would block; call again when writable.
 * Other errors are terminal for this frame.
 */
HA_API ha_status_t haip_unix_tx_flush(int fd, haip_unix_tx_t *tx);

/* Initialize an incremental receiver with caller-provided payload storage. */
HA_API ha_status_t haip_unix_rx_init(haip_unix_rx_t *rx,
                                     void *payload_buffer,
                                     size_t payload_capacity,
                                     uint32_t max_frame_size);

/*
 * Consume at most one complete frame.
 * HA_OK returns one frame and writes its payload size.
 * HA_ERR_BUSY means more readable data is needed.
 * The returned payload is borrowed from rx->payload until the next read.
 */
HA_API ha_status_t haip_unix_rx_read(int fd,
                                     haip_unix_rx_t *rx,
                                     size_t *out_payload_size);

#ifdef __cplusplus
}
#endif
#endif
