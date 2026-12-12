#ifndef HYPERAPPS_HAIP_UNIX_SERVER_H
#define HYPERAPPS_HAIP_UNIX_SERVER_H

#include <stdint.h>
#include "hyperapps/runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HAIP_UNIX_PATH_MAX 107u

/*
 * Nonblocking Linux AF_UNIX stream listener.
 * The caller owns accepted descriptors and must close them.
 * The server only unlinks the socket path if it still names the inode
 * created by haip_unix_server_open().
 */
typedef struct haip_unix_server {
  int fd;
  uint64_t socket_device;
  uint64_t socket_inode;
  char path[HAIP_UNIX_PATH_MAX + 1u];
} haip_unix_server_t;

/* Initialize before first use; safe to call again after close. */
HA_API void haip_unix_server_init(haip_unix_server_t *server);

/*
 * Create, bind, chmod and listen on path. Existing filesystem entries are
 * never removed or replaced. The daemon must set a restrictive umask before
 * opening the listener and place the socket inside a private runtime directory.
 */
HA_API ha_status_t haip_unix_server_open(haip_unix_server_t *server,
                                         const char *path,
                                         int backlog);

/* Accept one connection and set it nonblocking + close-on-exec. */
HA_API ha_status_t haip_unix_server_accept(haip_unix_server_t *server,
                                           int *out_client_fd);

/* Close the listener and remove its socket path only if inode still matches. */
HA_API ha_status_t haip_unix_server_close(haip_unix_server_t *server);

#ifdef __cplusplus
}
#endif
#endif
