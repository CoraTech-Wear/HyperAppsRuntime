#ifndef HYPERAPPS_PROCESS_SUPERVISOR_H
#define HYPERAPPS_PROCESS_SUPERVISOR_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include "hyperapps/runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ha_process_state {
  HA_PROCESS_EMPTY = 0,
  HA_PROCESS_RUNNING = 1,
  HA_PROCESS_STOPPING = 2,
  HA_PROCESS_EXITED = 3
} ha_process_state_t;

typedef struct ha_process_ref {
  uint32_t slot_index;
  uint32_t generation;
} ha_process_ref_t;

#define HA_PROCESS_INHERITED_FD_MAX 16u

typedef struct ha_process_start_options {
  uint32_t struct_size;
  char *const *environment;
  const char *working_directory;
  const int *inherited_fds;
  size_t inherited_fd_count;
} ha_process_start_options_t;

typedef struct ha_process_slot {
  pid_t pid;
  uint32_t generation;
  uint64_t stop_deadline_ms;
  int exit_code;
  int term_signal;
  ha_process_state_t state;
} ha_process_slot_t;

typedef void (*ha_process_exit_callback_t)(pid_t pid, void *context);

typedef struct ha_process_supervisor {
  ha_process_slot_t *slots;
  size_t capacity;
  ha_process_exit_callback_t exit_callback;
  void *exit_callback_context;
  uint8_t initialized;
} ha_process_supervisor_t;

/* Caller owns the fixed slot array. All functions are owner-thread-only. */
HA_API ha_status_t ha_process_supervisor_init(
    ha_process_supervisor_t *supervisor,
    ha_process_slot_t *slots,
    size_t capacity);

/* Register a short, non-blocking callback invoked synchronously after reap. */
HA_API ha_status_t ha_process_supervisor_set_exit_callback(
    ha_process_supervisor_t *supervisor,
    ha_process_exit_callback_t callback,
    void *context);

/*
 * Start an absolute executable path with an argv vector. No shell is involved.
 * The host must validate executable ownership, package provenance and policy
 * before calling this API. argv must be NULL-terminated.
 */
HA_API ha_status_t ha_process_start(
    ha_process_supervisor_t *supervisor,
    const char *executable,
    char *const argv[],
    ha_process_ref_t *out_process);

HA_API ha_status_t ha_process_start_ex(
    ha_process_supervisor_t *supervisor,
    const char *executable,
    char *const argv[],
    const ha_process_start_options_t *options,
    ha_process_ref_t *out_process);

/* Request graceful termination; poll() escalates to SIGKILL after grace_ms. */
HA_API ha_status_t ha_process_stop(
    ha_process_supervisor_t *supervisor,
    ha_process_ref_t process,
    uint64_t now_ms,
    uint64_t grace_ms);

/* Reap exited children and escalate expired stop requests. */
HA_API ha_status_t ha_process_supervisor_poll(
    ha_process_supervisor_t *supervisor,
    uint64_t now_ms,
    size_t *out_reaped_count);

/* Read final status. The slot remains occupied until release(). */
HA_API ha_status_t ha_process_get_status(
    ha_process_supervisor_t *supervisor,
    ha_process_ref_t process,
    ha_process_state_t *out_state,
    int *out_exit_code,
    int *out_term_signal);

/* Release an exited slot and invalidate its handle. */
HA_API ha_status_t ha_process_release(
    ha_process_supervisor_t *supervisor,
    ha_process_ref_t process);

#ifdef __cplusplus
}
#endif
#endif
