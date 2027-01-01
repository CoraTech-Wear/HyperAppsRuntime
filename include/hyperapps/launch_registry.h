#ifndef HYPERAPPS_LAUNCH_REGISTRY_H
#define HYPERAPPS_LAUNCH_REGISTRY_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/broker_control.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ha_launch_entry {
  char app_id[HA_BROKER_APP_ID_SIZE + 1u];
  uint8_t nonce[HA_BROKER_LAUNCH_NONCE_SIZE];
  uint32_t child_pid;
  uint32_t slot_index;
  uint64_t broker_epoch;
  uint8_t active;
  uint8_t channel_pending;
  uint8_t channel_registered;
  uint8_t slot_registered;
} ha_launch_entry_t;

typedef struct ha_launch_registry {
  ha_launch_entry_t *entries;
  size_t capacity;
  uint8_t initialized;
} ha_launch_registry_t;

/* Caller owns storage. All operations are owner-thread-only. */
HA_API ha_status_t ha_launch_registry_init(ha_launch_registry_t *registry,
                                            ha_launch_entry_t *entries,
                                            size_t capacity);

/*
 * Record a launch only after the trusted Broker has authenticated the launch
 * request and the installer-backed app policy has been checked. This API does
 * not perform those checks or generate the nonce.
 */
HA_API ha_status_t ha_launch_registry_record(ha_launch_registry_t *registry,
                                              const char *app_id,
                                              uint32_t child_pid,
                                              const uint8_t nonce[HA_BROKER_LAUNCH_NONCE_SIZE],
                                              uint64_t broker_epoch);

/*
 * Two-phase channel registration. begin_match reserves a launch record but
 * does not consume it; the caller must commit only after FD adoption succeeds,
 * or abort when adoption fails. All operations are owner-thread-only.
 */
HA_API ha_status_t ha_launch_registry_begin_match(
    ha_launch_registry_t *registry,
    const ha_broker_registration_t *registration,
    uint64_t broker_epoch,
    const char **out_trusted_app_id);
HA_API ha_status_t ha_launch_registry_commit_match(
    ha_launch_registry_t *registry,
    const ha_broker_registration_t *registration,
    uint64_t broker_epoch);
HA_API ha_status_t ha_launch_registry_abort_match(
    ha_launch_registry_t *registry,
    const ha_broker_registration_t *registration,
    uint64_t broker_epoch);

/* Compatibility helper: begin + commit without an external adoption step. */
HA_API ha_status_t ha_launch_registry_match(ha_launch_registry_t *registry,
                                             const ha_broker_registration_t *registration,
                                             uint64_t broker_epoch,
                                             const char **out_trusted_app_id);

/* Revoke all launch records for an exited child or a disconnected Broker epoch. */
HA_API size_t ha_launch_registry_revoke_pid(ha_launch_registry_t *registry,
                                             uint32_t child_pid);
HA_API size_t ha_launch_registry_revoke_epoch(ha_launch_registry_t *registry,
                                               uint64_t broker_epoch);

/* Bind an adopted HAIP slot to an exact committed launch tuple.
 * Slot 0 is valid, so call only when slot_registered is set. */
HA_API ha_status_t ha_launch_registry_bind_slot(
    ha_launch_registry_t *registry,
    const ha_broker_registration_t *registration,
    uint64_t broker_epoch,
    uint32_t slot_index);
HA_API ha_status_t ha_launch_registry_unbind_slot(
    ha_launch_registry_t *registry,
    uint32_t slot_index);

#ifdef __cplusplus
}
#endif
#endif
