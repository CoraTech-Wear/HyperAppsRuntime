#ifndef HYPERAPPS_LAUNCH_BROKER_LINUX_H
#define HYPERAPPS_LAUNCH_BROKER_LINUX_H

#include <sys/types.h>
#include "hyperapps/broker_control.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Receive one REGISTER_CHANNEL packet from an already accepted AF_UNIX
 * SOCK_SEQPACKET control connection. The broker UID must be distinct from
 * ordinary_app_uid; same-UID deployments cannot authenticate this boundary.
 *
 * On success, ownership of *out_channel_fd transfers to the caller.
 * On every failure, all received SCM_RIGHTS descriptors are closed.
 * This validates the transport peer and descriptor shape only. The caller
 * must still verify the launch table, nonce, installed app record and policy.
 */
HA_API ha_status_t ha_broker_linux_receive_registration(
    int control_fd,
    uid_t trusted_broker_uid,
    gid_t trusted_broker_gid,
    uid_t ordinary_app_uid,
    ha_broker_registration_t *out_registration,
    int *out_channel_fd);

#ifdef __cplusplus
}
#endif
#endif
