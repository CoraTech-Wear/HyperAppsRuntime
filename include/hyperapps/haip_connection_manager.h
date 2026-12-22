#ifndef HYPERAPPS_HAIP_CONNECTION_MANAGER_H
#define HYPERAPPS_HAIP_CONNECTION_MANAGER_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/haip_session.h"
#include "hyperapps/haip_unix.h"
#include "hyperapps/haip_unix_server.h"
#include "hyperapps/broker_control.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HAIP_CONNECTION_MANAGER_MAX_CLIENTS 32u

typedef struct haip_connection_slot {
  int fd;
  haip_unix_peer_credentials_t peer;
  char trusted_app_id[HAIP_APP_ID_MAX + 1u];
  uint32_t broker_child_pid;
  uint64_t broker_epoch;
  uint8_t broker_launch_nonce[HA_BROKER_LAUNCH_NONCE_SIZE];
  uint8_t broker_managed;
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

typedef struct haip_connection_manager {
  haip_unix_server_t *server;
  haip_connection_slot_t *slots;
  size_t slot_count;
  uint32_t max_frame_size;
  haip_peer_identity_fn resolve_identity;
  haip_session_id_fn generate_session_id;
  haip_connection_message_fn on_message;
  void *callback_context;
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
 * Ownership of connected_fd transfers to the manager only on HA_OK.
 */
HA_API ha_status_t haip_connection_manager_adopt_broker_channel(
    haip_connection_manager_t *manager,
    int connected_fd,
    const char *trusted_app_id,
    size_t *out_slot_index);

/*
 * Adopt a channel bound to one verified Broker launch instance. The caller
 * must authenticate the Broker and validate the launch record before calling.
 * The manager retains the PID/nonce/epoch tuple for deterministic revocation.
 */
HA_API ha_status_t haip_connection_manager_adopt_broker_launch_channel(
    haip_connection_manager_t *manager,
    int connected_fd,
    const char *trusted_app_id,
    uint32_t child_pid,
    const uint8_t launch_nonce[HA_BROKER_LAUNCH_NONCE_SIZE],
    uint64_t broker_epoch,
    size_t *out_slot_index);

/* Revoke all channels belonging to a disconnected Broker epoch or exited child. */
HA_API size_t haip_connection_manager_revoke_broker_epoch(
    haip_connection_manager_t *manager,
    uint64_t broker_epoch);
HA_API size_t haip_connection_manager_revoke_broker_child(
    haip_connection_manager_t *manager,
    uint32_t child_pid);

/* Wait for and process one poll cycle. Returns HA_ERR_BUSY on timeout. */
HA_API ha_status_t haip_connection_manager_poll_once(
    haip_connection_manager_t *manager,
    int timeout_ms);

/* Queue one response/event/error frame. One in-flight frame per client. */
HA_API ha_status_t haip_connection_manager_send(
    haip_connection_manager_t *manager,
    size_t slot_index,
    const haip_message_t *message);

/* Close all accepted clients; does not close the listening server. */
HA_API void haip_connection_manager_close_all(
    haip_connection_manager_t *manager);

#ifdef __cplusplus
}
#endif
#endif
