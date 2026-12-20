#define _GNU_SOURCE
#include "hyperapps/secure_random.h"
#include <errno.h>
#include <fcntl.h>
#include <sys/random.h>
#include <unistd.h>

ha_status_t ha_secure_random_bytes(void *buffer, size_t length) {
  unsigned char *out = (unsigned char *)buffer;
  size_t offset = 0u;
  if (buffer == NULL && length != 0u) return HA_ERR_INVALID_ARGUMENT;
  while (offset < length) {
    ssize_t n = getrandom(out + offset, length - offset, 0);
    if (n > 0) { offset += (size_t)n; continue; }
    if (n < 0 && errno == EINTR) continue;
    if (n < 0 && (errno == ENOSYS || errno == EPERM)) break;
    return HA_ERR_IO;
  }
  if (offset == length) return HA_OK;
  {
    int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return HA_ERR_IO;
    while (offset < length) {
      ssize_t n = read(fd, out + offset, length - offset);
      if (n > 0) { offset += (size_t)n; continue; }
      if (n < 0 && errno == EINTR) continue;
      (void)close(fd);
      return HA_ERR_IO;
    }
    if (close(fd) < 0) return HA_ERR_IO;
  }
  return HA_OK;
}
