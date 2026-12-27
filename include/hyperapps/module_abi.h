#ifndef HYPERAPPS_MODULE_ABI_H
#define HYPERAPPS_MODULE_ABI_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * HyperApps Module ABI v1: language-neutral local SDK contract.
 *
 * These C structures are NOT wire frames and must never be copied directly
 * into HAIP. The transport codec encodes each field explicitly. All pointers
 * below are borrowed local-process pointers and are valid only for the
 * documented call/callback lifetime. They are never shared with another
 * process or exposed as Wasm linear-memory addresses.
 */
#define HA_MODULE_ABI_VERSION_1 1u
#define HA_MODULE_ABI_V1_SYMBOL "ha_module_get_client_api_v1"
#define HA_MODULE_INTERFACE_ID_MAX 127u
#define HA_MODULE_METHOD_ID_MAX 63u
#define HA_MODULE_VALUE_MAX_COUNT 64u

typedef uint64_t ha_module_request_id_t;
typedef uint64_t ha_module_data_handle_t;
typedef struct ha_module_client ha_module_client_t;

typedef enum ha_module_event_type {
  HA_MODULE_EVENT_NOTIFICATION = 1,
  HA_MODULE_EVENT_STATE_CHANGED = 2,
  HA_MODULE_EVENT_STREAM_READY = 3,
  HA_MODULE_EVENT_PROVIDER_STOPPING = 4
} ha_module_event_type_t;

typedef enum ha_module_value_type {
  HA_MODULE_VALUE_NULL = 0,
  HA_MODULE_VALUE_BOOL = 1,
  HA_MODULE_VALUE_I64 = 2,
  HA_MODULE_VALUE_U64 = 3,
  HA_MODULE_VALUE_F64 = 4,
  HA_MODULE_VALUE_UTF8 = 5,
  HA_MODULE_VALUE_BYTES = 6,
  HA_MODULE_VALUE_HANDLE = 7
} ha_module_value_type_t;

typedef struct ha_module_value {
  uint32_t struct_size;
  uint32_t type;
  union {
    uint8_t boolean_value;
    int64_t i64_value;
    uint64_t u64_value;
    double f64_value;
    struct { const char *data; uint32_t size; } utf8;
    struct { const void *data; uint32_t size; } bytes;
    ha_module_data_handle_t handle;
  } as;
} ha_module_value_t;

typedef struct ha_module_result {
  uint32_t struct_size;
  ha_status_t status;
  const ha_module_value_t *values;
  uint32_t value_count;
} ha_module_result_t;

typedef struct ha_module_event {
  uint32_t struct_size;
  uint32_t event_type;
  const char *interface_id;
  uint32_t interface_id_size;
  const char *event_id;
  uint32_t event_id_size;
  const ha_module_value_t *values;
  uint32_t value_count;
} ha_module_event_t;

typedef void (*ha_module_completion_fn)(
    void *user_data, ha_module_request_id_t request_id,
    const ha_module_result_t *result);
typedef void (*ha_module_event_fn)(
    void *user_data, const ha_module_event_t *event);

typedef struct ha_module_call {
  uint32_t struct_size;
  const char *interface_id;
  uint32_t interface_id_size;
  uint16_t interface_major;
  uint16_t interface_minor_min;
  const char *method_id;
  uint32_t method_id_size;
  const ha_module_value_t *arguments;
  uint32_t argument_count;
  uint64_t deadline_monotonic_ms; /* zero means no caller deadline */
  ha_module_completion_fn completion;
  void *user_data;
} ha_module_call_t;

typedef struct ha_module_client_api_v1 {
  uint32_t struct_size;
  uint32_t abi_version;
  /*
   * Copies/validates request data before returning. Completion is delivered
   * only while the client dispatch context is pumped; never on the UI owner
   * or Module Router thread.
   */
  ha_status_t (*call_async)(
      ha_module_client_t *client, const ha_module_call_t *call,
      ha_module_request_id_t *out_request_id);
  ha_status_t (*cancel)(
      ha_module_client_t *client, ha_module_request_id_t request_id);
  ha_status_t (*set_event_callback)(
      ha_module_client_t *client, ha_module_event_fn callback,
      void *user_data);
  ha_status_t (*dispatch)(
      ha_module_client_t *client, uint32_t max_callbacks,
      uint32_t *out_dispatched);
  /* Runtime revokes outstanding requests/subscriptions and invalidates handles. */
  ha_status_t (*client_close)(ha_module_client_t *client);
} ha_module_client_api_v1_t;

HA_API ha_status_t ha_module_value_validate(const ha_module_value_t *value);
HA_API ha_status_t ha_module_call_validate(const ha_module_call_t *call);

typedef const ha_module_client_api_v1_t *(*ha_module_get_client_api_v1_fn)(
    uint32_t requested_abi);

/* Validate local ABI objects before they enter the Module Router. */
ha_status_t ha_module_value_validate(const ha_module_value_t *value);
ha_status_t ha_module_call_validate(const ha_module_call_t *call);

/*
 * Runtime creates an authenticated client after package/session authorization.
 * Application code cannot construct an authoritative principal or client.
 * Result/event values and their nested buffers are borrowed only for the
 * duration of the callback. Retain data by copying it or acquiring a Runtime
 * data handle with explicitly granted rights.
 */

#ifdef __cplusplus
}
#endif

#endif /* HYPERAPPS_MODULE_ABI_H */