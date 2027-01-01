#define _GNU_SOURCE
#include "hyperapps/launch_broker_linux.h"

#include <assert.h>
#include <fcntl.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static void put_be16(uint8_t *p, uint16_t value) {
  p[0] = (uint8_t)(value >> 8);
  p[1] = (uint8_t)value;
}
static void put_be32(uint8_t *p, uint32_t value) {
  p[0] = (uint8_t)(value >> 24);
  p[1] = (uint8_t)(value >> 16);
  p[2] = (uint8_t)(value >> 8);
  p[3] = (uint8_t)value;
}
static void make_record(uint8_t record[HA_BROKER_REGISTER_RECORD_SIZE]) {
  memset(record, 0, HA_BROKER_REGISTER_RECORD_SIZE);
  memcpy(record, "HABR", 4u);
  put_be16(record + 4u, HA_BROKER_PROTOCOL_VERSION);
  put_be16(record + 6u, HA_BROKER_MSG_REGISTER_CHANNEL);
  put_be16(record + 8u, 10u);
  record[12] = 1u;
  put_be32(record + 28u, 42u);
  memcpy(record + 32u, "reader.app", 10u);
}
static int send_packet(int control_fd, const uint8_t *record,
                       size_t record_size, const int *fds, size_t fd_count) {
  struct msghdr message;
  struct iovec vector;
  union {
    struct cmsghdr alignment;
    unsigned char bytes[CMSG_SPACE(sizeof(int) * 2u)];
  } ancillary;
  memset(&message, 0, sizeof(message));
  memset(&ancillary, 0, sizeof(ancillary));
  vector.iov_base = (void *)record;
  vector.iov_len = record_size;
  message.msg_iov = &vector;
  message.msg_iovlen = 1u;
  if (fd_count != 0u) {
    struct cmsghdr *header;
    message.msg_control = ancillary.bytes;
    message.msg_controllen = CMSG_SPACE(sizeof(int) * fd_count);
    header = CMSG_FIRSTHDR(&message);
    header->cmsg_level = SOL_SOCKET;
    header->cmsg_type = SCM_RIGHTS;
    header->cmsg_len = CMSG_LEN(sizeof(int) * fd_count);
    memcpy(CMSG_DATA(header), fds, sizeof(int) * fd_count);
  }
  return sendmsg(control_fd, &message, 0) == (ssize_t)record_size;
}
static void run_case(size_t fd_count, int expect_success) {
  int control[2];
  int channel[2];
  int extra[2];
  int passed[2];
  size_t i;
  uint8_t record[HA_BROKER_REGISTER_RECORD_SIZE];
  ha_broker_registration_t decoded;
  int adopted = -1;
  assert(socketpair(AF_UNIX, SOCK_SEQPACKET, 0, control) == 0);
  assert(socketpair(AF_UNIX, SOCK_STREAM, 0, channel) == 0);
  assert(socketpair(AF_UNIX, SOCK_STREAM, 0, extra) == 0);
  passed[0] = channel[0];
  passed[1] = extra[0];
  make_record(record);
  assert(send_packet(control[0], record, sizeof(record), passed, fd_count));
  {
    ha_status_t status = ha_broker_linux_receive_registration(
        control[1], getuid(), getgid(), (uid_t)(getuid() + 1u),
        &decoded, &adopted);
    if (expect_success) {
      assert(status == HA_OK);
      assert(adopted >= 0);
      {
        int descriptor_flags = fcntl(adopted, F_GETFD, 0);
        int status_flags = fcntl(adopted, F_GETFL, 0);
        assert(descriptor_flags >= 0);
        assert(status_flags >= 0);
        assert((descriptor_flags & FD_CLOEXEC) != 0);
        assert((status_flags & O_NONBLOCK) != 0);
      }
      assert(strcmp(decoded.app_id, "reader.app") == 0);
      (void)close(adopted);
    } else {
      assert(status == HA_ERR_INVALID_ARGUMENT);
      assert(adopted == -1);
    }
  }
  for (i = 0u; i < 2u; ++i) {
    (void)close(control[i]);
    (void)close(channel[i]);
    (void)close(extra[i]);
  }
}
int main(void) {
  int control[2];
  int channel[2];
  ha_broker_registration_t decoded;
  int adopted = -1;
  assert(socketpair(AF_UNIX, SOCK_SEQPACKET, 0, control) == 0);
  assert(socketpair(AF_UNIX, SOCK_STREAM, 0, channel) == 0);
  assert(send_packet(control[0], (const uint8_t *)"x", 1u, &channel[0], 1u));
  assert(ha_broker_linux_receive_registration(
      control[1], getuid(), getgid(), getuid(), &decoded, &adopted) ==
      HA_ERR_PERMISSION);
  assert(adopted == -1);
  (void)close(control[0]); (void)close(control[1]);
  (void)close(channel[0]); (void)close(channel[1]);
  run_case(1u, 1);
  run_case(0u, 0);
  run_case(2u, 0);
  {
    int listener = -1;
    int client = -1;
    int accepted = -1;
    struct sockaddr_un address;
    socklen_t address_length;
    assert(ha_broker_linux_open_control_listener("ha.broker.test", 4,
                                                  &listener) == HA_OK);
    assert(listener >= 0);
    {
      int listener_flags = fcntl(listener, F_GETFD, 0);
      assert(listener_flags >= 0 && (listener_flags & FD_CLOEXEC) != 0);
    }
    assert(ha_broker_linux_open_control_listener("../bad", 4,
                                                  &client) == HA_ERR_INVALID_ARGUMENT);
    assert(client == -1);
    client = socket(AF_UNIX, SOCK_SEQPACKET, 0);
    assert(client >= 0);
    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    address.sun_path[0] = '\0';
    memcpy(address.sun_path + 1u, "ha.broker.test", 14u);
    address_length = (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 15u);
    assert(connect(client, (struct sockaddr *)&address, address_length) == 0);
    assert(ha_broker_linux_accept_control(listener, getuid(), getgid(),
                                           (uid_t)(getuid() + 1u),
                                           &accepted) == HA_OK);
    assert(accepted >= 0);
    {
      int descriptor_flags = fcntl(accepted, F_GETFD, 0);
      int status_flags = fcntl(accepted, F_GETFL, 0);
      assert(descriptor_flags >= 0);
      assert(status_flags >= 0);
      assert((descriptor_flags & FD_CLOEXEC) != 0);
      assert((status_flags & O_NONBLOCK) != 0);
    }
    (void)close(accepted);
    assert(ha_broker_linux_accept_control(listener, getuid(), getgid(),
                                           getuid(), &accepted) == HA_ERR_PERMISSION);
    (void)close(client);
    (void)close(listener);
  }
  (void)puts("Linux broker transport tests passed");
  return 0;
}
