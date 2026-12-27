#define _GNU_SOURCE
#include "hyperapps/launch_broker_linux.h"

#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static int valid_control_name(const char *name, size_t *out_length) {
  size_t length = 0u;
  if (name == NULL || out_length == NULL) return 0;
  while (length <= 100u && name[length] != '\0') {
    unsigned char ch = (unsigned char)name[length];
    if (!((ch >= (unsigned char)'a' && ch <= (unsigned char)'z') ||
          (ch >= (unsigned char)'A' && ch <= (unsigned char)'Z') ||
          (ch >= (unsigned char)'0' && ch <= (unsigned char)'9') ||
          ch == (unsigned char)'_' || ch == (unsigned char)'-' ||
          ch == (unsigned char)'.')) return 0;
    ++length;
  }
  if (length == 0u || length > 100u) return 0;
  *out_length = length;
  return 1;
}

ha_status_t ha_broker_linux_open_control_listener(
    const char *name, int backlog, int *out_listener_fd) {
  struct sockaddr_un address;
  size_t name_length;
  int fd;
  int flags;
  socklen_t address_length;
  if (out_listener_fd == NULL || backlog <= 0 ||
      !valid_control_name(name, &name_length)) return HA_ERR_INVALID_ARGUMENT;
  *out_listener_fd = -1;
  fd = socket(AF_UNIX, SOCK_SEQPACKET, 0);
  if (fd < 0) return HA_ERR_IO;
  flags = fcntl(fd, F_GETFD);
  if (flags < 0 || fcntl(fd, F_SETFD, flags | FD_CLOEXEC) < 0) {
    (void)close(fd);
    return HA_ERR_IO;
  }
  flags = fcntl(fd, F_GETFL);
  if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
    (void)close(fd);
    return HA_ERR_IO;
  }
  memset(&address, 0, sizeof(address));
  address.sun_family = AF_UNIX;
  address.sun_path[0] = '\0';
  memcpy(address.sun_path + 1u, name, name_length);
  address_length = (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1u + name_length);
  if (bind(fd, (struct sockaddr *)&address, address_length) < 0 ||
      listen(fd, backlog) < 0) {
    (void)close(fd);
    return HA_ERR_IO;
  }
  *out_listener_fd = fd;
  return HA_OK;
}

static int set_fd_flags(int fd) {
  int descriptor_flags = fcntl(fd, F_GETFD, 0);
  int status_flags = fcntl(fd, F_GETFL, 0);
  if (descriptor_flags < 0 || status_flags < 0 ||
      fcntl(fd, F_SETFD, descriptor_flags | FD_CLOEXEC) < 0 ||
      fcntl(fd, F_SETFL, status_flags | O_NONBLOCK) < 0) return -1;
  return 0;
}

static void close_received_fds(struct msghdr *message) {
  struct cmsghdr *header;
  for (header = CMSG_FIRSTHDR(message); header != NULL;
       header = CMSG_NXTHDR(message, header)) {
    size_t payload_size;
    size_t count;
    size_t i;
    int *fds;
    if (header->cmsg_level != SOL_SOCKET || header->cmsg_type != SCM_RIGHTS ||
        header->cmsg_len < CMSG_LEN(0u)) continue;
    payload_size = header->cmsg_len - CMSG_LEN(0u);
    count = payload_size / sizeof(int);
    fds = (int *)CMSG_DATA(header);
    for (i = 0u; i < count; ++i) (void)close(fds[i]);
  }
}

static ha_status_t validate_channel_fd(int fd) {
  int type = 0;
  socklen_t type_size = (socklen_t)sizeof(type);
  struct sockaddr_un local_address;
  struct sockaddr_un peer_address;
  socklen_t local_size = (socklen_t)sizeof(local_address);
  socklen_t peer_size = (socklen_t)sizeof(peer_address);
  if (getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &type_size) < 0 ||
      type != SOCK_STREAM) return HA_ERR_INVALID_ARGUMENT;
  memset(&local_address, 0, sizeof(local_address));
  memset(&peer_address, 0, sizeof(peer_address));
  if (getsockname(fd, (struct sockaddr *)&local_address, &local_size) < 0 ||
      getpeername(fd, (struct sockaddr *)&peer_address, &peer_size) < 0 ||
      local_address.sun_family != AF_UNIX ||
      peer_address.sun_family != AF_UNIX) return HA_ERR_INVALID_ARGUMENT;
  return HA_OK;
}

ha_status_t ha_broker_linux_accept_control(
    int listener_fd, uid_t trusted_broker_uid, gid_t trusted_broker_gid,
    uid_t ordinary_app_uid, int *out_control_fd) {
  struct ucred credentials;
  socklen_t credentials_size = (socklen_t)sizeof(credentials);
  int listener_type = 0;
  socklen_t listener_type_size = (socklen_t)sizeof(listener_type);
  int fd;
  if (listener_fd < 0 || out_control_fd == NULL) return HA_ERR_INVALID_ARGUMENT;
  *out_control_fd = -1;
  if (trusted_broker_uid == ordinary_app_uid) return HA_ERR_PERMISSION;
  if (getsockopt(listener_fd, SOL_SOCKET, SO_TYPE, &listener_type,
                 &listener_type_size) < 0 || listener_type != SOCK_SEQPACKET)
    return HA_ERR_INVALID_ARGUMENT;
  /*
   * accept()+fcntl() is used instead of accept4() so older libc headers and
   * runtimes can build this adapter. The broker is expected to serialize
   * descriptor creation with process spawning.
   */
  fd = accept(listener_fd, NULL, NULL);
  if (fd < 0) return (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
                         ? HA_ERR_BUSY : HA_ERR_IO;
  if (set_fd_flags(fd) < 0) {
    (void)close(fd);
    return HA_ERR_IO;
  }
  if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &credentials,
                 &credentials_size) < 0 ||
      credentials_size != (socklen_t)sizeof(credentials) ||
      credentials.uid != trusted_broker_uid ||
      credentials.gid != trusted_broker_gid) {
    (void)close(fd);
    return HA_ERR_PERMISSION;
  }
  *out_control_fd = fd;
  return HA_OK;
}

ha_status_t ha_broker_linux_receive_registration(
    int control_fd, uid_t trusted_broker_uid, gid_t trusted_broker_gid,
    uid_t ordinary_app_uid, ha_broker_registration_t *out_registration,
    int *out_channel_fd) {
  struct ucred credentials;
  socklen_t credentials_size = (socklen_t)sizeof(credentials);
  int control_type = 0;
  socklen_t control_type_size = (socklen_t)sizeof(control_type);
  uint8_t record[HA_BROKER_REGISTER_RECORD_SIZE];
  union {
    struct cmsghdr alignment;
    unsigned char bytes[CMSG_SPACE(sizeof(int) * 2u)];
  } ancillary;
  struct iovec vector;
  struct msghdr message;
  struct cmsghdr *header;
  int received_fd = -1;
  size_t fd_count = 0u;
  int unexpected_control = 0;
  ssize_t received;
  ha_status_t status;

  if (control_fd < 0 || out_registration == NULL || out_channel_fd == NULL)
    return HA_ERR_INVALID_ARGUMENT;
  *out_channel_fd = -1;
  memset(out_registration, 0, sizeof(*out_registration));
  if (trusted_broker_uid == ordinary_app_uid) return HA_ERR_PERMISSION;
  if (getsockopt(control_fd, SOL_SOCKET, SO_TYPE, &control_type,
                 &control_type_size) < 0 || control_type != SOCK_SEQPACKET)
    return HA_ERR_INVALID_ARGUMENT;
  if (getsockopt(control_fd, SOL_SOCKET, SO_PEERCRED, &credentials,
                 &credentials_size) < 0 ||
      credentials_size != (socklen_t)sizeof(credentials)) return HA_ERR_PERMISSION;
  if (credentials.uid != trusted_broker_uid ||
      credentials.gid != trusted_broker_gid) return HA_ERR_PERMISSION;

  memset(&message, 0, sizeof(message));
  memset(&ancillary, 0, sizeof(ancillary));
  vector.iov_base = record;
  vector.iov_len = sizeof(record);
  message.msg_iov = &vector;
  message.msg_iovlen = 1u;
  message.msg_control = ancillary.bytes;
  message.msg_controllen = sizeof(ancillary.bytes);
  do {
    received = recvmsg(control_fd, &message, 0);
  } while (received < 0 && errno == EINTR);
  if (received < 0) return HA_ERR_IO;

  for (header = CMSG_FIRSTHDR(&message); header != NULL;
       header = CMSG_NXTHDR(&message, header)) {
    size_t payload_size;
    size_t count;
    size_t i;
    int *fds;
    if (header->cmsg_level != SOL_SOCKET || header->cmsg_type != SCM_RIGHTS) {
      unexpected_control = 1;
      continue;
    }
    if (header->cmsg_len < CMSG_LEN(0u)) {
      unexpected_control = 1;
      continue;
    }
    payload_size = header->cmsg_len - CMSG_LEN(0u);
    if ((payload_size % sizeof(int)) != 0u) {
      unexpected_control = 1;
      continue;
    }
    count = payload_size / sizeof(int);
    fds = (int *)CMSG_DATA(header);
    for (i = 0u; i < count; ++i) {
      if (set_fd_flags(fds[i]) < 0) unexpected_control = 1;
      if (fd_count == 0u) received_fd = fds[i];
      ++fd_count;
    }
  }
  if ((message.msg_flags & (MSG_TRUNC | MSG_CTRUNC)) != 0 ||
      unexpected_control != 0 || (size_t)received != sizeof(record) ||
      fd_count != 1u) {
    close_received_fds(&message);
    return HA_ERR_INVALID_ARGUMENT;
  }

  status = ha_broker_registration_decode(record, sizeof(record), out_registration);
  if (status != HA_OK) {
    close_received_fds(&message);
    return status;
  }
  status = validate_channel_fd(received_fd);
  if (status != HA_OK) {
    close_received_fds(&message);
    memset(out_registration, 0, sizeof(*out_registration));
    return status;
  }
  *out_channel_fd = received_fd;
  return HA_OK;
}
