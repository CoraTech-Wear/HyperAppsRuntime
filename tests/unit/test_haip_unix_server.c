#define _POSIX_C_SOURCE 200809L
#include "hyperapps/haip_unix_server.h"
#include "hyperapps/haip_unix.h"

#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdio.h>
#include <sys/resource.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

int main(void) {
  haip_unix_server_t server;
  haip_unix_peer_credentials_t peer;
  struct sockaddr_un address;
  char path[HAIP_UNIX_PATH_MAX + 1u];
  char occupied_path[HAIP_UNIX_PATH_MAX + 1u];
  char replacement_path[HAIP_UNIX_PATH_MAX + 1u];
  int client_fd;
  int accepted_fd;
  int flags;
  int file_fd;
  struct rlimit old_limit;
  struct rlimit limited;
  int max_open_fd;
  int scan_fd;

  (void)snprintf(path, sizeof(path), "/tmp/ha-runtime-%ld.sock", (long)getpid());
  (void)snprintf(occupied_path, sizeof(occupied_path), "/tmp/ha-runtime-%ld.lock", (long)getpid());
  (void)snprintf(replacement_path, sizeof(replacement_path), "/tmp/ha-runtime-%ld.replace", (long)getpid());

  file_fd = open(occupied_path, O_CREAT | O_EXCL | O_WRONLY, 0600);
  assert(file_fd >= 0);
  assert(close(file_fd) == 0);

  haip_unix_server_init(&server);
  assert(haip_unix_server_open(&server, occupied_path, 4) == HA_ERR_BUSY);
  assert(access(occupied_path, F_OK) == 0);
  assert(unlink(occupied_path) == 0);

  assert(haip_unix_server_open(&server, path, 4) == HA_OK);
  assert(server.fd >= 0);
  flags = fcntl(server.fd, F_GETFD, 0);
  assert(flags >= 0 && (flags & FD_CLOEXEC) != 0);
  assert(access(path, F_OK) == 0);
  {
    struct stat socket_info;
    assert(lstat(path, &socket_info) == 0);
    assert(S_ISSOCK(socket_info.st_mode));
    assert((socket_info.st_mode & 0777) == 0600);
    assert(socket_info.st_uid == geteuid());
  }
  assert(haip_unix_server_accept(&server, &accepted_fd) == HA_ERR_BUSY);

  client_fd = socket(AF_UNIX, SOCK_STREAM, 0);
  assert(client_fd >= 0);
  memset(&address, 0, sizeof(address));
  address.sun_family = AF_UNIX;
  (void)strncpy(address.sun_path, path, sizeof(address.sun_path) - 1u);
  assert(connect(client_fd, (const struct sockaddr *)&address,
                 (socklen_t)(offsetof(struct sockaddr_un, sun_path) + strlen(path) + 1u)) == 0);

  assert(haip_unix_server_accept(&server, &accepted_fd) == HA_OK);
  flags = fcntl(accepted_fd, F_GETFL, 0);
  assert(flags >= 0 && (flags & O_NONBLOCK) != 0);
  flags = fcntl(accepted_fd, F_GETFD, 0);
  assert(flags >= 0 && (flags & FD_CLOEXEC) != 0);
  assert(haip_unix_get_peer_credentials(accepted_fd, &peer) == HA_OK);
  assert(peer.pid == (int32_t)getpid());

  assert(close(accepted_fd) == 0);
  assert(close(client_fd) == 0);

  /*
   * Queue a connection, lower RLIMIT_NOFILE, and fill every descriptor slot.
   * Merely lowering the limit to max-open-fd + 1 is insufficient because
   * holes below that descriptor may still be available to accept().
   */
  {
    int fillers[4096];
    size_t filler_count = 0u;
    client_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    assert(client_fd >= 0);
    assert(connect(client_fd, (const struct sockaddr *)&address,
                   (socklen_t)(offsetof(struct sockaddr_un, sun_path) + strlen(path) + 1u)) == 0);
    assert(getrlimit(RLIMIT_NOFILE, &old_limit) == 0);
    max_open_fd = -1;
    for (scan_fd = 0; (rlim_t)scan_fd < old_limit.rlim_cur; ++scan_fd) {
      if (fcntl(scan_fd, F_GETFD, 0) >= 0) max_open_fd = scan_fd;
    }
    assert(max_open_fd >= 0);
    limited = old_limit;
    limited.rlim_cur = (rlim_t)max_open_fd + 1u;
    assert(setrlimit(RLIMIT_NOFILE, &limited) == 0);
    while (filler_count < (sizeof(fillers) / sizeof(fillers[0]))) {
      file_fd = open("/dev/null", O_RDONLY);
      if (file_fd < 0) break;
      fillers[filler_count++] = file_fd;
    }
    /*
     * Some sanitizer runtimes keep every descriptor below max_open_fd busy,
     * so there may be no holes to fill (filler_count == 0) and the limit
     * itself is already exhausted. Accept must still report HA_ERR_LIMIT.
     */
    assert(filler_count < (sizeof(fillers) / sizeof(fillers[0])));
    assert(errno == EMFILE);
    assert(haip_unix_server_accept(&server, &accepted_fd) == HA_ERR_LIMIT);
    assert(accepted_fd == -1);
    if (filler_count > 0u) {
      assert(close(fillers[--filler_count]) == 0);
    } else {
      limited.rlim_cur = (rlim_t)max_open_fd + 2u;
      assert(setrlimit(RLIMIT_NOFILE, &limited) == 0);
    }
    assert(haip_unix_server_accept(&server, &accepted_fd) == HA_OK);
    assert(close(accepted_fd) == 0);
    assert(close(client_fd) == 0);
    while (filler_count > 0u) {
      assert(close(fillers[--filler_count]) == 0);
    }
    assert(setrlimit(RLIMIT_NOFILE, &old_limit) == 0);
  }

  assert(haip_unix_server_close(&server) == HA_OK);
  assert(access(path, F_OK) != 0);
  assert(server.fd == -1);

  haip_unix_server_init(&server);
  assert(haip_unix_server_open(&server, replacement_path, 4) == HA_OK);
  assert(unlink(replacement_path) == 0);
  file_fd = open(replacement_path, O_CREAT | O_EXCL | O_WRONLY, 0600);
  assert(file_fd >= 0);
  assert(close(file_fd) == 0);
  assert(haip_unix_server_close(&server) == HA_OK);
  assert(access(replacement_path, F_OK) == 0);
  assert(unlink(replacement_path) == 0);

  puts("HAIP Unix server tests passed");
  return 0;
}
