#ifndef HYPERAPPS_SERVICE_H
#define HYPERAPPS_SERVICE_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HA_SERVICE_ID_MAX 63u
#define HA_SERVICE_APP_ID_MAX 63u

typedef enum ha_service_execution {
  HA_SERVICE_EXEC_RESIDENT = 1,
  HA_SERVICE_EXEC_PROCESS = 2
} ha_service_execution_t;

typedef enum ha_service_state {
  HA_SERVICE_STOPPED = 0,
  HA_SERVICE_RUNNING = 1
} ha_service_state_t;

typedef struct ha_service_ref {
  uint32_t slot_index;
  uint32_t generation;
} ha_service_ref_t;

typedef ha_status_t (*ha_service_start_fn)(void *context, void **out_instance);
typedef ha_status_t (*ha_service_stop_fn)(void *context, void *instance);
typedef ha_status_t (*ha_service_invoke_fn)(
    void *context,
    void *instance,
    const char *caller_app_id,
    const char *method,
    const char *request_json,
    size_t request_size,
    char *response_json,
    size_t response_capacity,
    size_t *out_response_size);

typedef struct ha_service_descriptor {
  uint32_t struct_size;
  char service_id[HA_SERVICE_ID_MAX + 1u];
  uint16_t api_major;
  uint16_t api_minor;
  ha_service_execution_t execution;
  uint64_t idle_timeout_ms;
  ha_service_start_fn start;
  ha_service_stop_fn stop;
  ha_service_invoke_fn invoke;
  void *context;
} ha_service_descriptor_t;

typedef struct ha_service_entry {
  ha_service_descriptor_t descriptor;
  void *instance;
  uint64_t idle_since_ms;
  uint32_t generation;
  uint32_t reference_count;
  uint32_t active_calls;
  ha_service_state_t state;
  uint8_t registered;
} ha_service_entry_t;

typedef struct ha_service_manager {
  ha_service_entry_t *entries;
  size_t capacity;
  uint8_t initialized;
} ha_service_manager_t;

/* Caller owns entries for the manager's entire lifetime. APIs are owner-thread-only. */
HA_API ha_status_t ha_service_manager_init(
    ha_service_manager_t *manager,
    ha_service_entry_t *entries,
    size_t capacity);

HA_API ha_status_t ha_service_register(
    ha_service_manager_t *manager,
    const ha_service_descriptor_t *descriptor);

HA_API ha_status_t ha_service_unregister(
    ha_service_manager_t *manager,
    const char *service_id);

/* Acquire starts a stopped service once; references are shared across callers. */
HA_API ha_status_t ha_service_acquire(
    ha_service_manager_t *manager,
    const char *service_id,
    uint64_t now_ms,
    ha_service_ref_t *out_ref);

HA_API ha_status_t ha_service_release(
    ha_service_manager_t *manager,
    ha_service_ref_t ref,
    uint64_t now_ms);

/* Synchronous callback; request/response buffers are borrowed for this call only. */
HA_API ha_status_t ha_service_invoke(
    ha_service_manager_t *manager,
    ha_service_ref_t ref,
    const char *caller_app_id,
    const char *method,
    const char *request_json,
    size_t request_size,
    char *response_json,
    size_t response_capacity,
    size_t *out_response_size);

/* Explicit owner-thread collection; no timer or background thread is created. */
HA_API ha_status_t ha_service_collect_idle(
    ha_service_manager_t *manager,
    uint64_t now_ms,
    size_t *out_stopped_count);

#ifdef __cplusplus
}
#endif
#endif
