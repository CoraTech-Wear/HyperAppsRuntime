#ifndef HYPERAPPS_MODULE_PENDING_H
#define HYPERAPPS_MODULE_PENDING_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/module_router.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HA_MODULE_PENDING_MAX 128u

typedef void (*ha_module_cancel_dispatch_fn)(
    void *context, const char *provider_app_id,
    uint64_t provider_session_id, ha_module_request_id_t runtime_request_id);

typedef struct ha_module_pending_entry {
  /* Runtime-wide correlation ID; never a client-provided HAIP request ID. */
  ha_module_request_id_t runtime_request_id;
  uint64_t caller_session_id;
  ha_module_request_id_t caller_request_id;
  uint64_t provider_session_id;
  uint64_t deadline_monotonic_ms;
  char caller_app_id[HA_MODULE_PROVIDER_ID_MAX + 1u];
  char provider_app_id[HA_MODULE_PROVIDER_ID_MAX + 1u];
  ha_module_completion_fn completion;
  void *user_data;
  uint8_t active;
} ha_module_pending_entry_t;

typedef struct ha_module_pending {
  ha_module_pending_entry_t *entries;
  size_t capacity;
  ha_module_request_id_t next_runtime_request_id;
  ha_module_cancel_dispatch_fn cancel_dispatch;
  void *cancel_context;
  uint8_t initialized;
} ha_module_pending_t;

/* Fixed-capacity, owner-thread-only request correlation table. */
HA_API ha_status_t ha_module_pending_init(
    ha_module_pending_t *pending, ha_module_pending_entry_t *storage,
    size_t capacity, ha_module_cancel_dispatch_fn cancel_dispatch,
    void *cancel_context);

/* Allocate a nonzero Runtime-wide ID not currently active in the table. */
HA_API ha_status_t ha_module_pending_allocate_id(
    ha_module_pending_t *pending, ha_module_request_id_t *out_request_id);

/*
 * Register after route resolution and before sending the provider CALL.
 * runtime_request_id is freshly allocated by the Runtime and unique among
 * active requests. Both HAIP sessions are authenticated session IDs.
 */
HA_API ha_status_t ha_module_pending_add(
    ha_module_pending_t *pending, ha_module_request_id_t runtime_request_id,
    uint64_t caller_session_id, ha_module_request_id_t caller_request_id,
    uint64_t provider_session_id, const char *caller_app_id,
    const char *provider_app_id, uint64_t deadline_monotonic_ms,
    ha_module_completion_fn completion, void *user_data);

/* Provider response must match both provider session and Runtime correlation ID. */
HA_API ha_status_t ha_module_pending_complete(
    ha_module_pending_t *pending, uint64_t provider_session_id,
    ha_module_request_id_t runtime_request_id,
    const ha_module_result_t *result);

/* Caller cancellation is looked up by authenticated session + original request ID. */
HA_API ha_status_t ha_module_pending_cancel(
    ha_module_pending_t *pending, uint64_t caller_session_id,
    ha_module_request_id_t caller_request_id);

/* Expires deadlines <= now_ms; returns number expired. */
HA_API size_t ha_module_pending_expire(
    ha_module_pending_t *pending, uint64_t now_ms);

/* Caller disconnect: cancel provider work and discard caller callback state. */
HA_API size_t ha_module_pending_caller_stopped(
    ha_module_pending_t *pending, uint64_t caller_session_id);

/* Provider disconnect: fail requests belonging to this exact provider session. */
HA_API size_t ha_module_pending_provider_stopped(
    ha_module_pending_t *pending, const char *provider_app_id,
    uint64_t provider_session_id);

#ifdef __cplusplus
}
#endif
#endif
