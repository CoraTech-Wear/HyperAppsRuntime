#define _POSIX_C_SOURCE 200809L
#include "hyperapps/haip_connection_manager.h"

#include <assert.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

typedef struct test_context {
  size_t messages;
  size_t close_events;
  haip_connection_close_reason_t last_close_reason;
} test_context_t;

static void on_close(void *context,
                     haip_connection_manager_t *manager,
                     size_t slot_index,
                     haip_connection_close_reason_t reason) {
  test_context_t *state = (test_context_t *)context;
  (void)manager;
  (void)slot_index;
  state->close_events++;
  state->last_close_reason = reason;
}

static ha_status_t resolve_identity(void *context,
                                    const haip_unix_peer_credentials_t *peer,
                                    char out_app_id[HAIP_APP_ID_MAX + 1u]) {
  (void)context;
  if (peer->pid != (int32_t)getpid() || peer->uid != (uint32_t)getuid()) {
    return HA_ERR_PERMISSION;
  }
  (void)strncpy(out_app_id, "test.app", HAIP_APP_ID_MAX);
  out_app_id[HAIP_APP_ID_MAX] = '\0';
  return HA_OK;
}

static ha_status_t generate_session(void *context, uint64_t *out_session_id) {
  (void)context;
  *out_session_id = UINT64_C(0x12345678);
  return HA_OK;
}

static void on_message(void *context,
                       haip_connection_manager_t *manager,
                       size_t slot_index,
                       const haip_message_t *message) {
  test_context_t *state = (test_context_t *)context;
  haip_message_t response;
  memset(&response, 0, sizeof(response));
  response.type = HAIP_MSG_RESPONSE;
  response.request_id = message->request_id;
  response.session_id = message->session_id;
  response.data_json = "{\"ok\":true}";
  response.data_json_size = strlen(response.data_json);
  assert(haip_connection_manager_send(manager, slot_index, &response) == HA_OK);
  state->messages++;
}

static void write_all(int fd, const void *buffer, size_t size) {
  const unsigned char *bytes = (const unsigned char *)buffer;
  size_t used = 0u;
  while (used < size) {
    ssize_t count = write(fd, bytes + used, size - used);
    assert(count > 0);
    used += (size_t)count;
  }
}

static void read_all(int fd, void *buffer, size_t size) {
  unsigned char *bytes = (unsigned char *)buffer;
  size_t used = 0u;
  while (used < size) {
    ssize_t count = read(fd, bytes + used, size - used);
    assert(count > 0);
    used += (size_t)count;
  }
}

static void send_message(int fd, const haip_message_t *message) {
  char json[1024];
  uint8_t header[HAIP_HEADER_SIZE];
  size_t json_size = 0u;
  assert(haip_message_encode(message, json, sizeof(json), &json_size) == HA_OK);
  assert(haip_encode_header((uint32_t)json_size, 2048u, header) == HA_OK);
  write_all(fd, header, sizeof(header));
  write_all(fd, json, json_size);
}

static haip_message_t receive_message(int fd) {
  uint8_t header[HAIP_HEADER_SIZE];
  uint32_t size = 0u;
  char json[2048];
  haip_message_t message;
  read_all(fd, header, sizeof(header));
  assert(haip_decode_header(header, 2048u, &size) == HA_OK);
  assert(size <= sizeof(json));
  read_all(fd, json, (size_t)size);
  assert(haip_message_decode(json, (size_t)size, &message) == HA_OK);
  return message;
}

int main(void) {
  haip_unix_server_t server;
  haip_connection_slot_t slot;
  haip_connection_manager_t manager;
  test_context_t context;
  struct sockaddr_un address;
  char path[HAIP_UNIX_PATH_MAX + 1u];
  uint8_t rx_buffer[2048];
  char tx_buffer[2048];
  haip_message_t message;
  haip_message_t received;
  int client_fd;
  int broker_pair[2];
  size_t adopted_slot = SIZE_MAX;
  mode_t old_mask;

  memset(&context, 0, sizeof(context));
  (void)snprintf(path, sizeof(path), "/tmp/ha-manager-%ld.sock", (long)getpid());
  old_mask = umask(0077);
  haip_unix_server_init(&server);
  assert(haip_unix_server_open(&server, path, 8) == HA_OK);
  (void)umask(old_mask);

  assert(haip_connection_slot_init(&slot, rx_buffer, sizeof(rx_buffer),
                                  tx_buffer, sizeof(tx_buffer), 2048u) == HA_OK);
  assert(haip_connection_manager_init(&manager, &server, &slot, 1u, 2048u,
                                      resolve_identity, generate_session,
                                      on_message, &context) == HA_OK);
  assert(haip_connection_manager_set_close_callback(
      &manager, on_close, &context) == HA_OK);

  client_fd = socket(AF_UNIX, SOCK_STREAM, 0);
  assert(client_fd >= 0);
  memset(&address, 0, sizeof(address));
  address.sun_family = AF_UNIX;
  (void)strncpy(address.sun_path, path, sizeof(address.sun_path) - 1u);
  assert(connect(client_fd, (const struct sockaddr *)&address,
                 (socklen_t)(offsetof(struct sockaddr_un, sun_path) + strlen(path) + 1u)) == 0);
  assert(haip_connection_manager_poll_once(&manager, 1000) == HA_OK);

  memset(&message, 0, sizeof(message));
  message.type = HAIP_MSG_HELLO;
  (void)strncpy(message.app_id, "test.app", HAIP_APP_ID_MAX);
  send_message(client_fd, &message);
  assert(haip_connection_manager_poll_once(&manager, 1000) == HA_OK);
  assert(haip_connection_manager_poll_once(&manager, 1000) == HA_OK);
  received = receive_message(client_fd);
  assert(received.type == HAIP_MSG_WELCOME);
  assert(received.session_id == UINT64_C(0x12345678));

  memset(&message, 0, sizeof(message));
  message.type = HAIP_MSG_REQUEST;
  message.request_id = 7u;
  message.session_id = received.session_id;
  (void)strncpy(message.service_id, "echo", HAIP_SERVICE_ID_MAX);
  (void)strncpy(message.method, "ping", HAIP_METHOD_MAX);
  message.data_json = "{}";
  message.data_json_size = 2u;
  send_message(client_fd, &message);
  assert(haip_connection_manager_poll_once(&manager, 1000) == HA_OK);
  assert(context.messages == 1u);
  assert(haip_connection_manager_poll_once(&manager, 1000) == HA_OK);
  received = receive_message(client_fd);
  assert(received.type == HAIP_MSG_RESPONSE);
  assert(received.request_id == 7u);
  assert(received.session_id == message.session_id);

  assert(close(client_fd) == 0);
  assert(haip_connection_manager_poll_once(&manager, 1000) == HA_OK);
  assert(slot.fd == -1);
  assert(context.close_events == 1u);
  assert(context.last_close_reason == HAIP_CONNECTION_CLOSED_EOF);
  haip_connection_manager_close_all(&manager);
  assert(socketpair(AF_UNIX, SOCK_STREAM, 0, broker_pair) == 0);
  /* Direct adoption must reject a descriptor lacking atomic CLOEXEC. */
  assert(haip_connection_manager_adopt_broker_channel(
      &manager, broker_pair[0], "broker.test", &adopted_slot) == HA_ERR_PERMISSION);
  assert(slot.fd < 0);
  {
    int flags = fcntl(broker_pair[0], F_GETFD, 0);
    assert(flags >= 0);
    assert(fcntl(broker_pair[0], F_SETFD, flags | FD_CLOEXEC) == 0);
  }
  assert(haip_connection_manager_adopt_broker_channel(
      &manager, broker_pair[0], "broker.test", &adopted_slot) == HA_OK);
  assert(adopted_slot == 0u);
  assert(strcmp(slot.trusted_app_id, "broker.test") == 0);
  assert(slot.fd == broker_pair[0]);
  assert(haip_connection_manager_close_slot(&manager, 0u) == HA_OK);
  assert(slot.fd == -1);
  assert(slot.trusted_app_id[0] == '\0');
  assert(context.close_events == 2u);
  assert(context.last_close_reason == HAIP_CONNECTION_CLOSED_EXPLICIT);
  assert(haip_connection_manager_close_slot(&manager, 0u) == HA_OK);
  /* Idempotent close must not emit a second close notification. */
  assert(context.close_events == 2u);
  assert(haip_connection_manager_send(&manager, 0u, &message) == HA_ERR_DISCONNECTED);
  assert(haip_connection_manager_close_slot(&manager, 1u) == HA_ERR_INVALID_ARGUMENT);
  assert(close(broker_pair[1]) == 0);

  /* A closed slot retains its caller-owned buffers and can be reused. */
  assert(socketpair(AF_UNIX, SOCK_STREAM, 0, broker_pair) == 0);
  {
    int flags = fcntl(broker_pair[0], F_GETFD, 0);
    assert(flags >= 0);
    assert(fcntl(broker_pair[0], F_SETFD, flags | FD_CLOEXEC) == 0);
  }
  assert(haip_connection_manager_adopt_broker_channel(
      &manager, broker_pair[0], "broker.again", &adopted_slot) == HA_OK);
  assert(adopted_slot == 0u);
  assert(strcmp(slot.trusted_app_id, "broker.again") == 0);
  assert(haip_connection_manager_close_slot(&manager, 0u) == HA_OK);
  assert(close(broker_pair[1]) == 0);
  assert(haip_unix_server_close(&server) == HA_OK);
  puts("HAIP connection manager tests passed");
  return 0;
}
