#ifndef HYPERAPPS_MINIAPP_BRIDGE_H
#define HYPERAPPS_MINIAPP_BRIDGE_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/client.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Host-neutral MiniApp bridge SDK.
 *
 * This library deliberately contains no JavaScript-engine or platform socket
 * dependency. A host supplies a non-blocking transport; its event loop feeds
 * decoded responses back on the bridge owner's thread.
 */
typedef struct ha_miniapp_bridge ha_miniapp_bridge_t;
typedef ha_client_response_fn ha_miniapp_bridge_completion_fn;
typedef ha_client_send_fn ha_miniapp_bridge_send_fn;
typedef ha_client_cancel_fn ha_miniapp_bridge_cancel_fn;

typedef struct ha_miniapp_bridge_config {
  uint32_t struct_size;
  uint32_t abi_version;
  const ha_allocator_t *allocator;
  uint32_t max_pending_requests;
  uint32_t max_json_bytes;
  void *transport_user_data;
  ha_miniapp_bridge_send_fn send_request;
  ha_miniapp_bridge_cancel_fn cancel_request;
} ha_miniapp_bridge_config_t;

#define HA_MINIAPP_BRIDGE_DEFAULT_MAX_JSON_BYTES (256u * 1024u)
#define HA_MINIAPP_BRIDGE_CONFIG_INIT { \
  (uint32_t)sizeof(ha_miniapp_bridge_config_t), HA_ABI_VERSION, NULL, 32u, \
  HA_MINIAPP_BRIDGE_DEFAULT_MAX_JSON_BYTES, NULL, NULL, NULL }

HA_API ha_status_t ha_miniapp_bridge_create(
    const ha_miniapp_bridge_config_t *config,
    ha_miniapp_bridge_t **out_bridge);
HA_API ha_status_t ha_miniapp_bridge_connect(ha_miniapp_bridge_t *bridge);
HA_API ha_status_t ha_miniapp_bridge_call(
    ha_miniapp_bridge_t *bridge, const char *service_id, const char *method,
    const char *params_json, size_t params_size,
    ha_miniapp_bridge_completion_fn completion, void *user_data,
    uint64_t *out_request_id);
/* Feed a decoded HAIP response on the bridge owner's thread. */
HA_API ha_status_t ha_miniapp_bridge_deliver(
    ha_miniapp_bridge_t *bridge, uint64_t request_id, ha_status_t status,
    const char *result_json, size_t result_size);
HA_API ha_status_t ha_miniapp_bridge_cancel(
    ha_miniapp_bridge_t *bridge, uint64_t request_id);
HA_API ha_status_t ha_miniapp_bridge_disconnect(ha_miniapp_bridge_t *bridge);
HA_API uint32_t ha_miniapp_bridge_pending_count(
    const ha_miniapp_bridge_t *bridge);
HA_API uint32_t ha_miniapp_bridge_max_json_bytes(
    const ha_miniapp_bridge_t *bridge);
HA_API void ha_miniapp_bridge_destroy(ha_miniapp_bridge_t *bridge);

#ifdef __cplusplus
}
#endif
#endif
