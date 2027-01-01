#ifndef HYPERAPPS_HAIP_CONNECTION_MANAGER_H
#define HYPERAPPS_HAIP_CONNECTION_MANAGER_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/haip_session.h"
#include "hyperapps/haip_unix.h"
#include "hyperapps/haip_unix_server.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HAIP_CONNECTION_MANAGER_MAX_CLIENTS 32u

typedef struct haip_connection_slot {
  int fd;
  haip_unix_peer_credentials_t peer;
  char trusted_app_id[HAIP_APP_ID_MAX + 1u];
  haip_session_t session;
  haip_unix_rx_t rx;
  haip_unix_tx_t tx;
  uint8_t *rx_storage;
  size_t rx_capacity;
  char *tx_storage;
  size_t tx_capacity;
  uint8_t tx_active;
} haip_connection_slot_t;

struct haip_connection_manager;

typedef ha_status_t (*haip_peer_identity_fn)(
    void *context,
    const haip_unix_peer_credentials_t *peer,
    char out_app_id[HAIP_APP_ID_MAX + 1u]);

typedef ha_status_t (*haip_session_id_fn)(void *context, uint64_t *out_session_id);

typedef void (*haip_connection_message_fn)(
    void *context,
    struct haip_connection_manager *manager,
    size_t slot_index,
    const haip_message_t *message);

typedef enum haip_connection_close_reason {
  HAIP_CONNECTION_CLOSED_EXPLICIT = 0,
  HAIP_CONNECTION_CLOSED_EOF = 1,
  HAIP_CONNECTION_CLOSED_PROTOCOL_ERROR = 2,
  HAIP_CONNECTION_CLOSED_SEND_ERROR = 3,
  HAIP_CONNECTION_CLOSED_RECEIVE_ERROR = 4,
  HAIP_CONNECTION_CLOSED_POLL_ERROR = 5
} haip_connection_close_reason_t;

typedef void (*haip_connection_close_fn)(
    void *context,
    struct haip_connection_manager *manager,
    size_t slot_index,
    haip_connection_close_reason_t reason);

typedef struct haip_connection_manager {
  haip_unix_server_t *server;
  haip_connection_slot_t *slots;
  size_t slot_count;
  uint32_t max_frame_size;
  haip_peer_identity_fn resolve_identity;
  haip_session_id_fn generate_session_id;
  haip_connection_message_fn on_message;
  haip_connection_close_fn on_close;
  void *callback_context;
  void *close_callback_context;
  /* Temporarily omit the listener from one poll cycle after EMFILE/ENFILE. */
  uint8_t listener_backoff;
} haip_connection_manager_t;

/* Configure caller-owned per-client RX/TX buffers before manager init. */
HA_API ha_status_t haip_connection_slot_init(
    haip_connection_slot_t *slot,
    void *rx_storage,
    size_t rx_capacity,
    void *tx_storage,
    size_t tx_capacity,
    uint32_t max_frame_size);

/*
 * Initialize a single-owner-thread poll manager. The server must already be
 * open. All callbacks execute synchronously on the thread calling poll_once.
 * The identity resolver must map kernel credentials to an installed app.
 * The session ID callback must use a cryptographically secure random source.
 */
HA_API ha_status_t haip_connection_manager_init(
    haip_connection_manager_t *manager,
    haip_unix_server_t *server,
    haip_connection_slot_t *slots,
    size_t slot_count,
    uint32_t max_frame_size,
    haip_peer_identity_fn resolve_identity,
    haip_session_id_fn generate_session_id,
    haip_connection_message_fn on_message,
    void *callback_context);

/*
 * Adopt a connected app-side channel whose server-side peer endpoint was
 * delivered by the authenticated Launch Broker. The caller MUST authenticate
 * the broker control channel and bind app_id to a verified launch record
 * before calling this function. This function does not authenticate a broker,
 * verify package metadata, or establish process-exit revocation.
 * connected_fd must already have FD_CLOEXEC set atomically by the
 * descriptor-receive operation (for SCM_RIGHTS, use MSG_CMSG_CLOEXEC).
 * This function rejects descriptors without FD_CLOEXEC rather than setting it
 * with a racy fcntl(). Ownership transfers only on HA_OK.
 */
HA_API ha_status_t haip_connection_manager_adopt_broker_channel(
    haip_connection_manager_t *manager,
    int connected_fd,
    const char *trusted_app_id,
    size_t *out_slot_index);

/* Wait for and process one poll cycle. Returns HA_ERR_BUSY on timeout. */
HA_API ha_status_t haip_connection_manager_poll_once(
    haip_connection_manager_t *manager,
    int timeout_ms);

/* Queue one response/event/error frame. One in-flight frame per client. */
HA_API ha_status_t haip_connection_manager_send(
    haip_connection_manager_t *manager,
    size_t slot_index,
    const haip_message_t *message);

/*
 * Optional owner-thread close notification. It is invoked only for a
 * previously active slot, after the FD and slot state have been cleared.
 */
HA_API ha_status_t haip_connection_manager_set_close_callback(
    haip_connection_manager_t *manager,
    haip_connection_close_fn callback,
    void *context);

/*
 * Close one client slot. Closing an already-empty slot is successful.
 * The slot's caller-owned buffers remain configured and may be reused.
 */
HA_API ha_status_t haip_connection_manager_close_slot(
    haip_connection_manager_t *manager,
    size_t slot_index);

/* Close all accepted clients; does not close the listening server. */
HA_API void haip_connection_manager_close_all(
    haip_connection_manager_t *manager);

#ifdef __cplusplus
}
#endif
#endif
