#include "hyperapps/secure_random.h"

#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

ha_status_t ha_secure_random_bytes(void *buffer, size_t length) {
  unsigned char *out = (unsigned char *)buffer;
  size_t offset = 0u;
  int fd;

  if (buffer == NULL && length != 0u) return HA_ERR_INVALID_ARGUMENT;
  if (length == 0u) return HA_OK;

  /*
   * Use the kernel random-device interface rather than getrandom().
   * This keeps the runtime buildable against older glibc/uClibc headers
   * and symbol sets while still obtaining bytes from the OS CSPRNG.
   */
  fd = open("/dev/urandom", O_RDONLY
#ifdef O_CLOEXEC
            | O_CLOEXEC
#endif
  );
  if (fd < 0) return HA_ERR_IO;

#ifndef O_CLOEXEC
  {
    int flags = fcntl(fd, F_GETFD, 0);
    if (flags < 0 || fcntl(fd, F_SETFD, flags | FD_CLOEXEC) < 0) {
      (void)close(fd);
      return HA_ERR_IO;
    }
  }
#endif

  while (offset < length) {
    ssize_t count = read(fd, out + offset, length - offset);
    if (count > 0) {
      offset += (size_t)count;
      continue;
    }
    if (count < 0 && errno == EINTR) continue;
    (void)close(fd);
    return HA_ERR_IO;
  }

  if (close(fd) < 0) return HA_ERR_IO;
  return HA_OK;
}
