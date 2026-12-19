#define _GNU_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "hyperapps/haip_unix.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/socket.h>
#include <unistd.h>

ha_status_t haip_unix_get_peer_credentials(int fd,
                                                   haip_unix_peer_credentials_t *out) {
  struct ucred credentials;
  socklen_t length = (socklen_t)sizeof(credentials);
  if (fd < 0 || out == NULL) return HA_ERR_INVALID_ARGUMENT;
  if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &credentials, &length) < 0) {
    if (errno == ENOTCONN || errno == EINVAL) return HA_ERR_BAD_STATE;
    return HA_ERR_IO;
  }
  if (length != (socklen_t)sizeof(credentials) || credentials.pid < 0) {
    return HA_ERR_IO;
  }
  out->pid = (int32_t)credentials.pid;
  out->uid = (uint32_t)credentials.uid;
  out->gid = (uint32_t)credentials.gid;
  return HA_OK;
}

ha_status_t haip_unix_set_nonblocking(int fd) {
  int flags;
  if (fd < 0) return HA_ERR_INVALID_ARGUMENT;
  flags = fcntl(fd, F_GETFL, 0);
  if (flags < 0) return HA_ERR_IO;
  if ((flags & O_NONBLOCK) != 0) return HA_OK;
  if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) return HA_ERR_IO;
  return HA_OK;
}

ha_status_t haip_unix_tx_init(haip_unix_tx_t *tx,
                              const void *payload,
                              size_t payload_size,
                              uint32_t max_frame_size) {
  ha_status_t status;
  if (tx == NULL || payload == NULL || payload_size == 0u ||
      payload_size > (size_t)UINT32_MAX ||
      payload_size > SIZE_MAX - (size_t)HAIP_HEADER_SIZE) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  status = haip_encode_header((uint32_t)payload_size, max_frame_size,
                              tx->header);
  if (status != HA_OK) return status;
  tx->payload = (const uint8_t *)payload;
  tx->payload_size = payload_size;
  tx->bytes_sent = 0u;
  return HA_OK;
}

ha_status_t haip_unix_tx_flush(int fd, haip_unix_tx_t *tx) {
  if (fd < 0 || tx == NULL || tx->payload == NULL ||
      tx->payload_size == 0u || tx->bytes_sent > HAIP_HEADER_SIZE + tx->payload_size) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  while (tx->bytes_sent < HAIP_HEADER_SIZE + tx->payload_size) {
    const uint8_t *data;
    size_t remaining;
    ssize_t written;
    if (tx->bytes_sent < HAIP_HEADER_SIZE) {
      data = tx->header + tx->bytes_sent;
      remaining = HAIP_HEADER_SIZE - tx->bytes_sent;
    } else {
      size_t payload_offset = tx->bytes_sent - HAIP_HEADER_SIZE;
      data = tx->payload + payload_offset;
      remaining = tx->payload_size - payload_offset;
    }
    if (remaining > (size_t)SSIZE_MAX) remaining = (size_t)SSIZE_MAX;
    written = send(fd, data, remaining, MSG_NOSIGNAL);
    if (written > 0) {
      tx->bytes_sent += (size_t)written;
      continue;
    }
    if (written == 0) return HA_ERR_DISCONNECTED;
    if (errno == EINTR) continue;
    if (errno == EAGAIN || errno == EWOULDBLOCK) return HA_ERR_BUSY;
    if (errno == EPIPE || errno == ECONNRESET) return HA_ERR_DISCONNECTED;
    return HA_ERR_IO;
  }
  return HA_OK;
}

ha_status_t haip_unix_rx_init(haip_unix_rx_t *rx,
                              void *payload_buffer,
                              size_t payload_capacity,
                              uint32_t max_frame_size) {
  if (rx == NULL || payload_buffer == NULL || payload_capacity == 0u ||
      max_frame_size == 0u || payload_capacity > (size_t)UINT32_MAX) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  rx->header_used = 0u;
  rx->payload_size = 0u;
  rx->payload_used = 0u;
  rx->max_frame_size = max_frame_size;
  rx->payload = (uint8_t *)payload_buffer;
  rx->payload_capacity = payload_capacity;
  return HA_OK;
}

ha_status_t haip_unix_rx_read(int fd,
                              haip_unix_rx_t *rx,
                              size_t *out_payload_size) {
  if (fd < 0 || rx == NULL || out_payload_size == NULL ||
      rx->payload == NULL || rx->max_frame_size == 0u) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  *out_payload_size = 0u;
  while (rx->header_used < HAIP_HEADER_SIZE) {
    ssize_t received = recv(fd, rx->header + rx->header_used,
                            HAIP_HEADER_SIZE - rx->header_used, 0);
    if (received > 0) {
      rx->header_used += (uint32_t)received;
      continue;
    }
    if (received == 0) return HA_ERR_DISCONNECTED;
    if (errno == EINTR) continue;
    if (errno == EAGAIN || errno == EWOULDBLOCK) return HA_ERR_BUSY;
    if (errno == ECONNRESET) return HA_ERR_DISCONNECTED;
    return HA_ERR_IO;
  }
  if (rx->payload_size == 0u) {
    ha_status_t status = haip_decode_header(rx->header, rx->max_frame_size,
                                            &rx->payload_size);
    if (status != HA_OK || (size_t)rx->payload_size > rx->payload_capacity) {
      rx->header_used = 0u;
      rx->payload_size = 0u;
      rx->payload_used = 0u;
      return status == HA_OK ? HA_ERR_LIMIT : status;
    }
  }
  while (rx->payload_used < (size_t)rx->payload_size) {
    size_t remaining = (size_t)rx->payload_size - rx->payload_used;
    ssize_t received;
    if (remaining > (size_t)SSIZE_MAX) remaining = (size_t)SSIZE_MAX;
    received = recv(fd, rx->payload + rx->payload_used, remaining, 0);
    if (received > 0) {
      rx->payload_used += (size_t)received;
      continue;
    }
    if (received == 0) return HA_ERR_DISCONNECTED;
    if (errno == EINTR) continue;
    if (errno == EAGAIN || errno == EWOULDBLOCK) return HA_ERR_BUSY;
    if (errno == ECONNRESET) return HA_ERR_DISCONNECTED;
    return HA_ERR_IO;
  }
  *out_payload_size = (size_t)rx->payload_size;
  rx->header_used = 0u;
  rx->payload_size = 0u;
  rx->payload_used = 0u;
  return HA_OK;
}
