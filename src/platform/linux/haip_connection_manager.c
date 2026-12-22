#define _POSIX_C_SOURCE 200809L
#include "hyperapps/haip_connection_manager.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <string.h>
#include <unistd.h>

#define HAIP_MANAGER_POLL_CAPACITY (HAIP_CONNECTION_MANAGER_MAX_CLIENTS + 1u)

static int haip_manager_valid_app_id(const char *value) {
  size_t i = 0u;
  if (value == NULL || value[0] == '\0') return 0;
  while (value[i] != '\0') {
    unsigned char ch = (unsigned char)value[i];
    if (i >= HAIP_APP_ID_MAX ||
        !((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
          (ch >= '0' && ch <= '9') || ch == '_' || ch == '-' || ch == '.')) {
      return 0;
    }
    i++;
  }
  return 1;
}

static void haip_manager_close_slot(haip_connection_slot_t *slot) {
  if (slot->fd >= 0) (void)close(slot->fd);
  slot->fd = -1;
  slot->tx_active = 0u;
  memset(&slot->peer, 0, sizeof(slot->peer));
  memset(slot->trusted_app_id, 0, sizeof(slot->trusted_app_id));
  slot->broker_child_pid = 0u;
  slot->broker_epoch = 0u;
  memset(slot->broker_launch_nonce, 0, sizeof(slot->broker_launch_nonce));
  slot->broker_managed = 0u;
  haip_session_close(&slot->session);
  memset(&slot->tx, 0, sizeof(slot->tx));
  if (slot->rx_storage != NULL && slot->rx_capacity > 0u) {
    (void)haip_unix_rx_init(&slot->rx, slot->rx_storage,
                            slot->rx_capacity, slot->rx.max_frame_size);
  }
}

ha_status_t haip_connection_slot_init(haip_connection_slot_t *slot,
                                      void *rx_storage,
                                      size_t rx_capacity,
                                      void *tx_storage,
                                      size_t tx_capacity,
                                      uint32_t max_frame_size) {
  if (slot == NULL || rx_storage == NULL || rx_capacity == 0u ||
      tx_storage == NULL || tx_capacity == 0u || max_frame_size == 0u ||
      rx_capacity > (size_t)UINT32_MAX) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  memset(slot, 0, sizeof(*slot));
  slot->fd = -1;
  slot->rx_storage = (uint8_t *)rx_storage;
  slot->rx_capacity = rx_capacity;
  slot->tx_storage = (char *)tx_storage;
  slot->tx_capacity = tx_capacity;
  haip_session_init(&slot->session);
  return haip_unix_rx_init(&slot->rx, rx_storage, rx_capacity, max_frame_size);
}

ha_status_t haip_connection_manager_init(
    haip_connection_manager_t *manager,
    haip_unix_server_t *server,
    haip_connection_slot_t *slots,
    size_t slot_count,
    uint32_t max_frame_size,
    haip_peer_identity_fn resolve_identity,
    haip_session_id_fn generate_session_id,
    haip_connection_message_fn on_message,
    void *callback_context) {
  size_t i;
  if (manager == NULL || server == NULL || server->fd < 0 ||
      slots == NULL || slot_count == 0u ||
      slot_count > HAIP_CONNECTION_MANAGER_MAX_CLIENTS ||
      max_frame_size == 0u || resolve_identity == NULL ||
      generate_session_id == NULL || on_message == NULL) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  for (i = 0u; i < slot_count; i++) {
    if (slots[i].fd >= 0 || slots[i].rx_storage == NULL ||
        slots[i].rx_capacity == 0u || slots[i].tx_storage == NULL ||
        slots[i].tx_capacity <= (size_t)HAIP_HEADER_SIZE) {
      return HA_ERR_BAD_STATE;
    }
    if (slots[i].rx.max_frame_size != max_frame_size) return HA_ERR_INVALID_ARGUMENT;
  }
  manager->server = server;
  manager->slots = slots;
  manager->slot_count = slot_count;
  manager->max_frame_size = max_frame_size;
  manager->resolve_identity = resolve_identity;
  manager->generate_session_id = generate_session_id;
  manager->on_message = on_message;
  manager->callback_context = callback_context;
  return HA_OK;
}

static ha_status_t haip_manager_accept_pending(haip_connection_manager_t *manager) {
  for (;;) {
    int fd = -1;
    size_t i;
    ha_status_t status = haip_unix_server_accept(manager->server, &fd);
    if (status == HA_ERR_BUSY) return HA_OK;
    if (status != HA_OK) return status;
    for (i = 0u; i < manager->slot_count; i++) {
      if (manager->slots[i].fd < 0) break;
    }
    if (i == manager->slot_count) {
      (void)close(fd);
      continue;
    }
    {
      haip_connection_slot_t *slot = &manager->slots[i];
      status = haip_unix_get_peer_credentials(fd, &slot->peer);
      if (status == HA_OK) {
        status = manager->resolve_identity(manager->callback_context,
                                           &slot->peer,
                                           slot->trusted_app_id);
      }
      if (status != HA_OK || !haip_manager_valid_app_id(slot->trusted_app_id)) {
        (void)close(fd);
        slot->fd = -1;
        memset(slot->trusted_app_id, 0, sizeof(slot->trusted_app_id));
        continue;
      }
      slot->fd = fd;
      slot->tx_active = 0u;
      haip_session_init(&slot->session);
      (void)haip_unix_rx_init(&slot->rx, slot->rx_storage,
                              slot->rx_capacity, manager->max_frame_size);
    }
  }
}

ha_status_t haip_connection_manager_send(haip_connection_manager_t *manager,
                                         size_t slot_index,
                                         const haip_message_t *message) {
  haip_connection_slot_t *slot;
  size_t encoded_size = 0u;
  ha_status_t status;
  if (manager == NULL || message == NULL || slot_index >= manager->slot_count) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  slot = &manager->slots[slot_index];
  if (slot->fd < 0 || slot->session.state != HAIP_SESSION_AUTHENTICATED) {
    return HA_ERR_DISCONNECTED;
  }
  if (slot->tx_active != 0u) return HA_ERR_BUSY;
  status = haip_message_encode(message, slot->tx_storage,
                               slot->tx_capacity, &encoded_size);
  if (status != HA_OK) return status;
  status = haip_unix_tx_init(&slot->tx, slot->tx_storage, encoded_size,
                             manager->max_frame_size);
  if (status != HA_OK) return status;
  slot->tx_active = 1u;
  return HA_OK;
}

static ha_status_t haip_manager_handle_frame(haip_connection_manager_t *manager,
                                             size_t slot_index,
                                             size_t frame_size) {
  haip_connection_slot_t *slot = &manager->slots[slot_index];
  haip_message_t message;
  ha_status_t status = haip_message_decode((const char *)slot->rx.payload,
                                           frame_size, &message);
  if (status != HA_OK) return status;
  if (slot->session.state == HAIP_SESSION_WAIT_HELLO) {
    haip_message_t welcome;
    uint64_t session_id = 0u;
    status = manager->generate_session_id(manager->callback_context, &session_id);
    if (status != HA_OK || session_id == 0u) return status == HA_OK ? HA_ERR_BAD_STATE : status;
    status = haip_session_accept_hello(&slot->session, &message,
                                       slot->trusted_app_id, session_id, &welcome);
    if (status != HA_OK) return status;
    return haip_connection_manager_send(manager, slot_index, &welcome);
  }
  status = haip_session_validate_message(&slot->session, &message);
  if (status != HA_OK) return status;
  manager->on_message(manager->callback_context, manager, slot_index, &message);
  return HA_OK;
}

static ha_status_t haip_manager_adopt_broker_channel(
    haip_connection_manager_t *manager,
    int connected_fd,
    const char *trusted_app_id,
    uint32_t child_pid,
    const uint8_t *launch_nonce,
    uint64_t broker_epoch,
    size_t *out_slot_index) {
  size_t i;
  int status_flags;
  int descriptor_flags;
  size_t nonce_index;
  uint8_t nonce_nonzero = 0u;
  if (manager == NULL || connected_fd < 0 || out_slot_index == NULL ||
      !haip_manager_valid_app_id(trusted_app_id) || manager->slots == NULL ||
      manager->slot_count == 0u) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  if (launch_nonce != NULL) {
    if (child_pid == 0u || broker_epoch == 0u) return HA_ERR_INVALID_ARGUMENT;
    for (nonce_index = 0u; nonce_index < HA_BROKER_LAUNCH_NONCE_SIZE; ++nonce_index)
      nonce_nonzero |= launch_nonce[nonce_index];
    if (nonce_nonzero == 0u) return HA_ERR_INVALID_ARGUMENT;
  } else if (child_pid != 0u || broker_epoch != 0u) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  for (i = 0u; i < manager->slot_count; ++i) {
    if (manager->slots[i].fd < 0) break;
  }
  if (i == manager->slot_count) return HA_ERR_LIMIT;
  status_flags = fcntl(connected_fd, F_GETFL, 0);
  descriptor_flags = fcntl(connected_fd, F_GETFD, 0);
  if (status_flags < 0 || descriptor_flags < 0 ||
      fcntl(connected_fd, F_SETFL, status_flags | O_NONBLOCK) < 0 ||
      fcntl(connected_fd, F_SETFD, descriptor_flags | FD_CLOEXEC) < 0) {
    return HA_ERR_IO;
  }
  {
    haip_connection_slot_t *slot = &manager->slots[i];
    slot->fd = connected_fd;
    slot->tx_active = 0u;
    memset(&slot->peer, 0, sizeof(slot->peer));
    memset(slot->trusted_app_id, 0, sizeof(slot->trusted_app_id));
    memcpy(slot->trusted_app_id, trusted_app_id, strlen(trusted_app_id) + 1u);
    slot->broker_child_pid = child_pid;
    slot->broker_epoch = broker_epoch;
    slot->broker_managed = launch_nonce != NULL ? 1u : 0u;
    memset(slot->broker_launch_nonce, 0, sizeof(slot->broker_launch_nonce));
    if (launch_nonce != NULL)
      memcpy(slot->broker_launch_nonce, launch_nonce, sizeof(slot->broker_launch_nonce));
    haip_session_init(&slot->session);
    if (haip_unix_rx_init(&slot->rx, slot->rx_storage,
                          slot->rx_capacity, manager->max_frame_size) != HA_OK) {
      slot->fd = -1;
      slot->trusted_app_id[0] = '\0';
      slot->broker_child_pid = 0u;
      slot->broker_epoch = 0u;
      slot->broker_managed = 0u;
      memset(slot->broker_launch_nonce, 0, sizeof(slot->broker_launch_nonce));
      return HA_ERR_BAD_STATE;
    }
  }
  *out_slot_index = i;
  return HA_OK;
}

ha_status_t haip_connection_manager_adopt_broker_channel(
    haip_connection_manager_t *manager,
    int connected_fd,
    const char *trusted_app_id,
    size_t *out_slot_index) {
  return haip_manager_adopt_broker_channel(manager, connected_fd, trusted_app_id,
                                            0u, NULL, 0u, out_slot_index);
}

ha_status_t haip_connection_manager_adopt_broker_launch_channel(
    haip_connection_manager_t *manager,
    int connected_fd,
    const char *trusted_app_id,
    uint32_t child_pid,
    const uint8_t launch_nonce[HA_BROKER_LAUNCH_NONCE_SIZE],
    uint64_t broker_epoch,
    size_t *out_slot_index) {
  if (launch_nonce == NULL) return HA_ERR_INVALID_ARGUMENT;
  return haip_manager_adopt_broker_channel(manager, connected_fd, trusted_app_id,
                                            child_pid, launch_nonce, broker_epoch,
                                            out_slot_index);
}

size_t haip_connection_manager_revoke_broker_epoch(
    haip_connection_manager_t *manager, uint64_t broker_epoch) {
  size_t i;
  size_t revoked = 0u;
  if (manager == NULL || manager->slots == NULL || broker_epoch == 0u) return 0u;
  for (i = 0u; i < manager->slot_count; ++i) {
    haip_connection_slot_t *slot = &manager->slots[i];
    if (slot->fd >= 0 && slot->broker_managed != 0u &&
        slot->broker_epoch == broker_epoch) {
      haip_manager_close_slot(slot);
      ++revoked;
    }
  }
  return revoked;
}

size_t haip_connection_manager_revoke_broker_child(
    haip_connection_manager_t *manager, uint32_t child_pid) {
  size_t i;
  size_t revoked = 0u;
  if (manager == NULL || manager->slots == NULL || child_pid == 0u) return 0u;
  for (i = 0u; i < manager->slot_count; ++i) {
    haip_connection_slot_t *slot = &manager->slots[i];
    if (slot->fd >= 0 && slot->broker_managed != 0u &&
        slot->broker_child_pid == child_pid) {
      haip_manager_close_slot(slot);
      ++revoked;
    }
  }
  return revoked;
}

ha_status_t haip_connection_manager_poll_once(haip_connection_manager_t *manager,
                                              int timeout_ms) {
  struct pollfd descriptors[HAIP_MANAGER_POLL_CAPACITY];
  size_t slot_map[HAIP_MANAGER_POLL_CAPACITY];
  nfds_t count = 1u;
  size_t i;
  int ready;
  int processed = 0;
  if (manager == NULL || manager->server == NULL ||
      manager->server->fd < 0 || timeout_ms < -1) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  descriptors[0].fd = manager->server->fd;
  descriptors[0].events = POLLIN;
  descriptors[0].revents = 0;
  slot_map[0] = SIZE_MAX;
  for (i = 0u; i < manager->slot_count; i++) {
    haip_connection_slot_t *slot = &manager->slots[i];
    if (slot->fd < 0) continue;
    descriptors[count].fd = slot->fd;
    descriptors[count].events = (short)(slot->tx_active != 0u ? POLLOUT : POLLIN);
    descriptors[count].revents = 0;
    slot_map[count] = i;
    count++;
  }
  do {
    ready = poll(descriptors, count, timeout_ms);
  } while (ready < 0 && errno == EINTR);
  if (ready == 0) return HA_ERR_BUSY;
  if (ready < 0) return HA_ERR_IO;

  if ((descriptors[0].revents & POLLIN) != 0) {
    ha_status_t status = haip_manager_accept_pending(manager);
    if (status != HA_OK) return status;
    processed++;
  }
  for (i = 1u; i < (size_t)count; i++) {
    short events = descriptors[i].revents;
    size_t slot_index = slot_map[i];
    haip_connection_slot_t *slot = &manager->slots[slot_index];
    if (slot->fd < 0) continue;
    if ((events & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
      haip_manager_close_slot(slot);
      processed++;
      continue;
    }
    if ((events & POLLOUT) != 0 && slot->tx_active != 0u) {
      ha_status_t status = haip_unix_tx_flush(slot->fd, &slot->tx);
      if (status == HA_OK) {
        slot->tx_active = 0u;
        memset(&slot->tx, 0, sizeof(slot->tx));
      } else if (status != HA_ERR_BUSY) {
        haip_manager_close_slot(slot);
      }
      processed++;
      continue;
    }
    if ((events & POLLIN) != 0 && slot->tx_active == 0u) {
      size_t frame_size = 0u;
      ha_status_t status = haip_unix_rx_read(slot->fd, &slot->rx, &frame_size);
      if (status == HA_OK) {
        status = haip_manager_handle_frame(manager, slot_index, frame_size);
        if (status != HA_OK) haip_manager_close_slot(slot);
      } else if (status != HA_ERR_BUSY) {
        haip_manager_close_slot(slot);
      }
      processed++;
    }
  }
  return processed > 0 ? HA_OK : HA_ERR_BUSY;
}

void haip_connection_manager_close_all(haip_connection_manager_t *manager) {
  size_t i;
  if (manager == NULL || manager->slots == NULL) return;
  for (i = 0u; i < manager->slot_count; i++) {
    haip_manager_close_slot(&manager->slots[i]);
  }
}
