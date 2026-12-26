#ifndef HYPERAPPS_BROKER_CONTROL_H
#define HYPERAPPS_BROKER_CONTROL_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HA_BROKER_REGISTER_RECORD_SIZE 95u
#define HA_BROKER_LAUNCH_NONCE_SIZE 16u
#define HA_BROKER_APP_ID_SIZE 63u
#define HA_BROKER_PROTOCOL_VERSION 1u
#define HA_BROKER_MSG_REGISTER_CHANNEL 1u

typedef struct ha_broker_registration {
  char app_id[HA_BROKER_APP_ID_SIZE + 1u];
  uint8_t launch_nonce[HA_BROKER_LAUNCH_NONCE_SIZE];
  uint32_t child_pid;
} ha_broker_registration_t;

/*
 * Decode one exact v1 REGISTER_CHANNEL record. This validates syntax only;
 * it does not authenticate the sender, verify an install record, or validate
 * an attached descriptor. Those checks belong to the daemon control transport.
 */
HA_API ha_status_t ha_broker_registration_decode(
    const void *record, size_t record_size,
    ha_broker_registration_t *out_registration);

#ifdef __cplusplus
}
#endif
#endif
