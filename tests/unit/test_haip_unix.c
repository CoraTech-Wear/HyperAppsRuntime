#include "hyperapps/haip_unix.h"

#include <assert.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int main(void) {
  int sockets[2] = {-1, -1};
  const char message[] = "{\"type\":\"ping\"}";
  uint8_t received[64];
  haip_unix_tx_t tx;
  haip_unix_rx_t rx;
  size_t received_size = 0u;
  ha_status_t status;
  haip_unix_peer_credentials_t peer;

  assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
  assert(haip_unix_set_nonblocking(sockets[0]) == HA_OK);
  assert(haip_unix_set_nonblocking(sockets[1]) == HA_OK);
  assert(haip_unix_get_peer_credentials(sockets[0], &peer) == HA_OK);
  assert(peer.pid > 0);
  assert(haip_unix_tx_init(&tx, message, sizeof(message) - 1u, 1024u) == HA_OK);
  assert(haip_unix_rx_init(&rx, received, sizeof(received), 1024u) == HA_OK);

  status = haip_unix_tx_flush(sockets[0], &tx);
  while (status == HA_ERR_BUSY) status = haip_unix_tx_flush(sockets[0], &tx);
  assert(status == HA_OK);

  status = haip_unix_rx_read(sockets[1], &rx, &received_size);
  while (status == HA_ERR_BUSY) status = haip_unix_rx_read(sockets[1], &rx, &received_size);
  assert(status == HA_OK);
  assert(received_size == sizeof(message) - 1u);
  assert(memcmp(received, message, received_size) == 0);

  {
    const uint8_t split_frame[] = {0u, 0u, 0u, 3u, 'a', 'b', 'c'};
    assert(send(sockets[0], split_frame, 5u, 0) == 5);
    assert(haip_unix_rx_read(sockets[1], &rx, &received_size) == HA_ERR_BUSY);
    assert(send(sockets[0], split_frame + 5u, 2u, 0) == 2);
    assert(haip_unix_rx_read(sockets[1], &rx, &received_size) == HA_OK);
    assert(received_size == 3u);
    assert(memcmp(received, "abc", 3u) == 0);
  }

  assert(haip_unix_tx_init(&tx, message, sizeof(message) - 1u, 8u) == HA_ERR_LIMIT);
  (void)close(sockets[0]);
  (void)close(sockets[1]);
  return 0;
}
