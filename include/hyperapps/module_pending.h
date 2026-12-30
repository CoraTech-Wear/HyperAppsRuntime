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
    ha_module_request_id_t request_id);

typedef struct ha_module_pending_entry {
  ha_module_request_id_t request_id;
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
  ha_module_cancel_dispatch_fn cancel_dispatch;
  void *cancel_context;
  uint8_t initialized;
} ha_module_pending_t;

/* Fixed-capacity, owner-thread-only request correlation table. */
HA_API ha_status_t ha_module_pending_init(
    ha_module_pending_t *pending, ha_module_pending_entry_t *storage,
    size_t capacity, ha_module_cancel_dispatch_fn cancel_dispatch,
    void *cancel_context);

/* Register after route resolution and before sending the provider CALL. */
HA_API ha_status_t ha_module_pending_add(
    ha_module_pending_t *pending, ha_module_request_id_t request_id,
    const char *caller_app_id, const char *provider_app_id,
    uint64_t deadline_monotonic_ms, ha_module_completion_fn completion,
    void *user_data);

/* Completes exactly one matching request; result is borrowed during callback. */
HA_API ha_status_t ha_module_pending_complete(
    ha_module_pending_t *pending, ha_module_request_id_t request_id,
    const ha_module_result_t *result);

/* Explicit cancel notifies provider transport and caller completion. */
HA_API ha_status_t ha_module_pending_cancel(
    ha_module_pending_t *pending, ha_module_request_id_t request_id);

/* Expires deadlines <= now_ms; returns number expired. */
HA_API size_t ha_module_pending_expire(
    ha_module_pending_t *pending, uint64_t now_ms);

/* Revokes all pending calls to a provider after process/session exit. */
HA_API size_t ha_module_pending_provider_stopped(
    ha_module_pending_t *pending, const char *provider_app_id);

#ifdef __cplusplus
}
#endif
#endif
