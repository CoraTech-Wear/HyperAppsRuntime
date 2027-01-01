#define _POSIX_C_SOURCE 200809L
#include "hyperapps/haip_unix_server.h"
#include "hyperapps/haip_unix.h"

#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

void haip_unix_server_init(haip_unix_server_t *server) {
  if (server == NULL) return;
  memset(server, 0, sizeof(*server));
  server->fd = -1;
}

static int haip_unix_server_path_matches(const haip_unix_server_t *server) {
  struct stat info;
  if (server->path[0] == '\0') return 0;
  if (lstat(server->path, &info) < 0) return 0;
  return S_ISSOCK(info.st_mode) &&
         (uint64_t)info.st_dev == server->socket_device &&
         (uint64_t)info.st_ino == server->socket_inode;
}

ha_status_t haip_unix_server_open(haip_unix_server_t *server,
                                  const char *path,
                                  int backlog) {
  struct sockaddr_un address;
  struct stat info;
  size_t path_length;
  int fd;
  int flags;

  if (server == NULL || path == NULL || backlog <= 0) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  path_length = strlen(path);
  if (path_length == 0u || path_length > HAIP_UNIX_PATH_MAX) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  if (server->fd >= 0) return HA_ERR_BAD_STATE;

  memset(&address, 0, sizeof(address));
  address.sun_family = AF_UNIX;
  memcpy(address.sun_path, path, path_length + 1u);

  fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
  if (fd < 0) return HA_ERR_IO;
  flags = fcntl(fd, F_GETFL, 0);
  if (flags < 0 ||
      fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0 ||
      0) {
    (void)close(fd);
    return HA_ERR_IO;
  }

  if (bind(fd, (const struct sockaddr *)&address,
           (socklen_t)(offsetof(struct sockaddr_un, sun_path) + path_length + 1u)) < 0) {
    (void)close(fd);
    return errno == EADDRINUSE ? HA_ERR_BUSY : HA_ERR_IO;
  }

  memset(server, 0, sizeof(*server));
  server->fd = fd;
  memcpy(server->path, path, path_length + 1u);
  if (lstat(path, &info) < 0 || !S_ISSOCK(info.st_mode) ||
      info.st_uid != geteuid()) {
    (void)haip_unix_server_close(server);
    return HA_ERR_IO;
  }
  /* Record identity before any later failure so cleanup can safely unlink it. */
  server->socket_device = (uint64_t)info.st_dev;
  server->socket_inode = (uint64_t)info.st_ino;
  /*
   * Do not rely solely on the daemon's umask: callers may open this listener
   * directly. Force owner-only access and verify the resulting inode/mode.
   */
  if (chmod(path, S_IRUSR | S_IWUSR) < 0 ||
      lstat(path, &info) < 0 || !S_ISSOCK(info.st_mode) ||
      info.st_uid != geteuid() || (info.st_mode & 0777) != 0600) {
    (void)haip_unix_server_close(server);
    return HA_ERR_PERMISSION;
  }
  server->socket_device = (uint64_t)info.st_dev;
  server->socket_inode = (uint64_t)info.st_ino;

  if (listen(fd, backlog) < 0) {
    (void)haip_unix_server_close(server);
    return HA_ERR_IO;
  }
  return HA_OK;
}

ha_status_t haip_unix_server_accept(haip_unix_server_t *server,
                                    int *out_client_fd) {
  int client_fd;
  if (server == NULL || out_client_fd == NULL || server->fd < 0) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  *out_client_fd = -1;
  for (;;) {
#if defined(SYS_accept4)
    client_fd = (int)syscall(SYS_accept4, server->fd, NULL, NULL,
                             SOCK_CLOEXEC | SOCK_NONBLOCK);
#else
    errno = ENOSYS;
    client_fd = -1;
#endif
    if (client_fd >= 0) break;
    if (errno == EINTR) continue;
    if (errno == EAGAIN || errno == EWOULDBLOCK) return HA_ERR_BUSY;
    if (errno == ECONNABORTED) return HA_ERR_BUSY;
    /* Resource pressure is recoverable; let the manager back off and retry. */
    if (errno == EMFILE || errno == ENFILE) return HA_ERR_LIMIT;
    return HA_ERR_IO;
  }
  {
    int descriptor_flags = fcntl(client_fd, F_GETFD, 0);
    if (descriptor_flags < 0 || (descriptor_flags & FD_CLOEXEC) == 0) {
    (void)close(client_fd);
      (void)close(client_fd);
      return HA_ERR_IO;
    }
  }
  *out_client_fd = client_fd;
  return HA_OK;
}

ha_status_t haip_unix_server_close(haip_unix_server_t *server) {
  ha_status_t result = HA_OK;
  if (server == NULL) return HA_ERR_INVALID_ARGUMENT;
  if (server->fd >= 0) {
    if (close(server->fd) < 0) result = HA_ERR_IO;
  }
  server->fd = -1;
  if (haip_unix_server_path_matches(server) && unlink(server->path) < 0) {
    result = HA_ERR_IO;
  }
  server->path[0] = '\0';
  server->socket_device = 0u;
  server->socket_inode = 0u;
  return result;
}
