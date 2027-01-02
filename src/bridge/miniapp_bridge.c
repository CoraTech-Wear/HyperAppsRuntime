#include "hyperapps/miniapp_bridge.h"

#include <string.h>
#include <stdlib.h>

struct ha_miniapp_bridge {
  ha_allocator_t allocator;
  ha_client_t *client;
  uint32_t max_json_bytes;
};

static void *bridge_default_alloc(void *user_data, size_t size) {
  (void)user_data;
  return malloc(size);
}

static void bridge_default_free(void *user_data, void *ptr) {
  (void)user_data;
  free(ptr);
}

static int bridge_allocator_valid(const ha_allocator_t *allocator) {
  return allocator != NULL &&
         allocator->struct_size >= sizeof(ha_allocator_t) &&
         allocator->alloc != NULL && allocator->free != NULL;
}

ha_status_t ha_miniapp_bridge_create(
    const ha_miniapp_bridge_config_t *config,
    ha_miniapp_bridge_t **out_bridge) {
  ha_allocator_t allocator;
  ha_miniapp_bridge_t *bridge;
  ha_client_config_t client_config = HA_CLIENT_CONFIG_INIT;
  ha_status_t status;

  if (out_bridge == NULL) return HA_ERR_INVALID_ARGUMENT;
  *out_bridge = NULL;
  if (config == NULL ||
      config->struct_size < sizeof(ha_miniapp_bridge_config_t) ||
      config->abi_version != HA_ABI_VERSION ||
      config->send_request == NULL ||
      config->max_pending_requests == 0u ||
      config->max_pending_requests > HA_CLIENT_MAX_PENDING_REQUESTS ||
      config->max_json_bytes == 0u) {
    return (config != NULL && config->abi_version != HA_ABI_VERSION)
               ? HA_ERR_ABI_MISMATCH : HA_ERR_INVALID_ARGUMENT;
  }

  if (config->allocator == NULL) {
    allocator.struct_size = (uint32_t)sizeof(allocator);
    allocator.user_data = NULL;
    allocator.alloc = bridge_default_alloc;
    allocator.free = bridge_default_free;
  } else {
    if (!bridge_allocator_valid(config->allocator)) {
      return HA_ERR_INVALID_ARGUMENT;
    }
    allocator = *config->allocator;
  }

  bridge = (ha_miniapp_bridge_t *)allocator.alloc(allocator.user_data,
                                                   sizeof(*bridge));
  if (bridge == NULL) return HA_ERR_NO_MEMORY;
  memset(bridge, 0, sizeof(*bridge));
  bridge->allocator = allocator;
  bridge->max_json_bytes = config->max_json_bytes;

  client_config.allocator = &bridge->allocator;
  client_config.max_pending_requests = config->max_pending_requests;
  client_config.transport_user_data = config->transport_user_data;
  client_config.send_request = config->send_request;
  client_config.cancel_request = config->cancel_request;
  status = ha_client_create(&client_config, &bridge->client);
  if (status != HA_OK) {
    allocator.free(allocator.user_data, bridge);
    return status;
  }
  *out_bridge = bridge;
  return HA_OK;
}

ha_status_t ha_miniapp_bridge_connect(ha_miniapp_bridge_t *bridge) {
  if (bridge == NULL) return HA_ERR_INVALID_ARGUMENT;
  return ha_client_set_connected(bridge->client, 1);
}

ha_status_t ha_miniapp_bridge_call(
    ha_miniapp_bridge_t *bridge, const char *service_id, const char *method,
    const char *params_json, size_t params_size,
    ha_miniapp_bridge_completion_fn completion, void *user_data,
    uint64_t *out_request_id) {
  if (bridge == NULL || params_json == NULL || params_size == 0u) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  if (params_size > bridge->max_json_bytes) return HA_ERR_LIMIT;
  return ha_client_request(bridge->client, service_id, method, params_json,
                           params_size, completion, user_data, out_request_id);
}

ha_status_t ha_miniapp_bridge_deliver(
    ha_miniapp_bridge_t *bridge, uint64_t request_id, ha_status_t status,
    const char *result_json, size_t result_size) {
  if (bridge == NULL) return HA_ERR_INVALID_ARGUMENT;
  if (result_size > bridge->max_json_bytes) return HA_ERR_LIMIT;
  return ha_client_deliver_response(bridge->client, request_id, status,
                                    result_json, result_size);
}

ha_status_t ha_miniapp_bridge_cancel(ha_miniapp_bridge_t *bridge,
                                     uint64_t request_id) {
  if (bridge == NULL) return HA_ERR_INVALID_ARGUMENT;
  return ha_client_cancel(bridge->client, request_id);
}

ha_status_t ha_miniapp_bridge_disconnect(ha_miniapp_bridge_t *bridge) {
  if (bridge == NULL) return HA_ERR_INVALID_ARGUMENT;
  return ha_client_disconnect(bridge->client);
}

uint32_t ha_miniapp_bridge_pending_count(
    const ha_miniapp_bridge_t *bridge) {
  return bridge == NULL ? 0u : ha_client_pending_count(bridge->client);
}

uint32_t ha_miniapp_bridge_max_json_bytes(
    const ha_miniapp_bridge_t *bridge) {
  return bridge == NULL ? 0u : bridge->max_json_bytes;
}

void ha_miniapp_bridge_destroy(ha_miniapp_bridge_t *bridge) {
  ha_allocator_t allocator;
  if (bridge == NULL) return;
  allocator = bridge->allocator;
  ha_client_destroy(bridge->client);
  allocator.free(allocator.user_data, bridge);
}
