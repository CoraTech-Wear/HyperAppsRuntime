#ifndef HYPERAPPS_LAUNCH_BROKER_LINUX_H
#define HYPERAPPS_LAUNCH_BROKER_LINUX_H

#include <sys/types.h>
#include "hyperapps/broker_control.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Create a nonblocking Linux abstract-namespace SOCK_SEQPACKET listener.
 * name is a 1..100 byte ASCII identifier without a leading NUL or slash.
 * Abstract sockets have no filesystem permissions: every accepted peer MUST
 * still be authenticated with SO_PEERCRED before processing any message.
 * The caller owns and must close *out_listener_fd.
 */
HA_API ha_status_t ha_broker_linux_open_control_listener(
    const char *name,
    int backlog,
    int *out_listener_fd);

/*
 * Accept one control connection and authenticate its kernel peer credentials.
 * The accepted FD is nonblocking and close-on-exec. The broker UID must be
 * distinct from ordinary_app_uid. Ownership transfers only on HA_OK.
 *
 * Compatibility note: this adapter uses accept()+fcntl() on older-libc
 * targets. The caller must invoke it on the broker's single owner thread and
 * serialize it with every fork/exec operation in the process. Do not call it
 * concurrently with process creation: older targets lack an atomic accept4()
 * path in this adapter, so FD_CLOEXEC cannot otherwise be guaranteed race-free.
 */
HA_API ha_status_t ha_broker_linux_accept_control(
    int listener_fd,
    uid_t trusted_broker_uid,
    gid_t trusted_broker_gid,
    uid_t ordinary_app_uid,
    int *out_control_fd);

/*
 * Receive one REGISTER_CHANNEL packet from an already accepted AF_UNIX
 * SOCK_SEQPACKET control connection. The broker UID must be distinct from
 * ordinary_app_uid; same-UID deployments cannot authenticate this boundary.
 *
 * On success, ownership of *out_channel_fd transfers to the caller.
 * On every failure, all received SCM_RIGHTS descriptors are closed.
 * The caller must serialize this function with fork/exec on older-libc
 * targets because received-FD close-on-exec is applied with fcntl().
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
