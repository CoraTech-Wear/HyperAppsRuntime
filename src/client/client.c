#include "hyperapps/client.h"
#include <string.h>
#include <stdlib.h>

typedef struct ha_pending_request {
  uint64_t request_id;
  ha_client_response_fn callback;
  void *user_data;
  int active;
} ha_pending_request_t;

struct ha_client {
  ha_allocator_t allocator;
  void *transport_user_data;
  ha_client_send_fn send_request;
  ha_client_cancel_fn cancel_request;
  ha_pending_request_t *pending;
  uint32_t capacity;
  uint32_t pending_count;
  uint64_t next_request_id;
  int connected;
};

static void *client_default_alloc(void *user_data, size_t size) {
  (void)user_data;
  return malloc(size);
}

static void client_default_free(void *user_data, void *ptr) {
  (void)user_data;
  free(ptr);
}

static int client_allocator_valid(const ha_allocator_t *allocator) {
  return allocator != NULL &&
         allocator->struct_size >= sizeof(ha_allocator_t) &&
         allocator->alloc != NULL && allocator->free != NULL;
}

static ha_pending_request_t *client_find_pending(ha_client_t *client,
                                                  uint64_t request_id) {
  uint32_t i;
  for (i = 0u; i < client->capacity; ++i) {
    if (client->pending[i].active &&
        client->pending[i].request_id == request_id) {
      return &client->pending[i];
    }
  }
  return NULL;
}

static ha_pending_request_t *client_find_free(ha_client_t *client) {
  uint32_t i;
  for (i = 0u; i < client->capacity; ++i) {
    if (!client->pending[i].active) return &client->pending[i];
  }
  return NULL;
}

static void client_complete(ha_client_t *client,
                            ha_pending_request_t *pending,
                            ha_status_t status,
                            const char *response_json,
                            size_t response_size) {
  ha_client_response_fn callback = pending->callback;
  void *user_data = pending->user_data;
  uint64_t request_id = pending->request_id;
  pending->active = 0;
  pending->callback = NULL;
  pending->user_data = NULL;
  pending->request_id = 0u;
  client->pending_count--;
  if (callback != NULL) {
    callback(user_data, request_id, status, response_json, response_size);
  }
}

ha_status_t ha_client_create(const ha_client_config_t *config,
                             ha_client_t **out_client) {
  ha_allocator_t allocator;
  ha_client_t *client;
  size_t pending_bytes;
  if (out_client == NULL) return HA_ERR_INVALID_ARGUMENT;
  *out_client = NULL;
  if (config == NULL || config->struct_size < sizeof(ha_client_config_t) ||
      config->abi_version != HA_ABI_VERSION || config->send_request == NULL ||
      config->max_pending_requests == 0u ||\n      config->max_pending_requests > HA_CLIENT_MAX_PENDING_REQUESTS) {
    return (config != NULL && config->abi_version != HA_ABI_VERSION)
               ? HA_ERR_ABI_MISMATCH : HA_ERR_INVALID_ARGUMENT;
  }
  if (config->allocator == NULL) {
    allocator.struct_size = (uint32_t)sizeof(allocator);
    allocator.user_data = NULL;
    allocator.alloc = client_default_alloc;
    allocator.free = client_default_free;
  } else {
    if (!client_allocator_valid(config->allocator)) return HA_ERR_INVALID_ARGUMENT;
    allocator = *config->allocator;
  }
  client = (ha_client_t *)allocator.alloc(allocator.user_data, sizeof(*client));
  if (client == NULL) return HA_ERR_NO_MEMORY;
  memset(client, 0, sizeof(*client));
  pending_bytes = (size_t)config->max_pending_requests * sizeof(*client->pending);
  client->pending = (ha_pending_request_t *)allocator.alloc(allocator.user_data,
                                                             pending_bytes);
  if (client->pending == NULL) {
    allocator.free(allocator.user_data, client);
    return HA_ERR_NO_MEMORY;
  }
  memset(client->pending, 0, pending_bytes);
  client->allocator = allocator;
  client->transport_user_data = config->transport_user_data;
  client->send_request = config->send_request;
  client->cancel_request = config->cancel_request;
  client->capacity = config->max_pending_requests;
  client->next_request_id = 1u;
  *out_client = client;
  return HA_OK;
}

ha_status_t ha_client_set_connected(ha_client_t *client, int connected) {
  if (client == NULL || (connected != 0 && connected != 1)) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  if (client->connected == connected) return HA_OK;
  if (connected == 0 && client->pending_count != 0u) return HA_ERR_BUSY;
  client->connected = connected;
  return HA_OK;
}

ha_status_t ha_client_request(ha_client_t *client,
                              const char *service_id,
                              const char *method,
                              const char *params_json,
                              size_t params_size,
                              ha_client_response_fn callback,
                              void *user_data,
                              uint64_t *out_request_id) {
  ha_pending_request_t *pending;
  uint64_t request_id;
  ha_status_t status;
  if (client == NULL || service_id == NULL || service_id[0] == '\0' ||
      method == NULL || method[0] == '\0' || params_json == NULL ||
      params_size == 0u || callback == NULL || out_request_id == NULL) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  *out_request_id = 0u;
  if (!client->connected) return HA_ERR_BAD_STATE;
  pending = client_find_free(client);
  if (pending == NULL) return HA_ERR_BUSY;
  request_id = client->next_request_id++;
  if (request_id == 0u) request_id = client->next_request_id++;
  while (client_find_pending(client, request_id) != NULL) {
    request_id = client->next_request_id++;
    if (request_id == 0u) request_id = client->next_request_id++;
  }
  pending->request_id = request_id;
  pending->callback = callback;
  pending->user_data = user_data;
  pending->active = 1;
  client->pending_count++;
  status = client->send_request(client->transport_user_data, request_id,
                                service_id, method, params_json, params_size);
  if (status != HA_OK) {
    pending->active = 0;
    pending->callback = NULL;
    pending->user_data = NULL;
    pending->request_id = 0u;
    client->pending_count--;
    return status;
  }
  *out_request_id = request_id;
  return HA_OK;
}

ha_status_t ha_client_deliver_response(ha_client_t *client,
                                       uint64_t request_id,
                                       ha_status_t status,
                                       const char *response_json,
                                       size_t response_size) {
  ha_pending_request_t *pending;
  if (client == NULL || request_id == 0u ||
      (response_size != 0u && response_json == NULL)) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  pending = client_find_pending(client, request_id);
  if (pending == NULL) return HA_ERR_NOT_FOUND;
  client_complete(client, pending, status, response_json, response_size);
  return HA_OK;
}

ha_status_t ha_client_cancel(ha_client_t *client, uint64_t request_id) {
  ha_pending_request_t *pending;
  ha_status_t status = HA_OK;
  if (client == NULL || request_id == 0u) return HA_ERR_INVALID_ARGUMENT;
  pending = client_find_pending(client, request_id);
  if (pending == NULL) return HA_ERR_NOT_FOUND;
  if (client->cancel_request != NULL) {
    status = client->cancel_request(client->transport_user_data, request_id);
    if (status != HA_OK) return status;
  }
  client_complete(client, pending, HA_ERR_CANCELLED, NULL, 0u);
  return HA_OK;
}

ha_status_t ha_client_disconnect(ha_client_t *client) {
  uint32_t i;
  if (client == NULL) return HA_ERR_INVALID_ARGUMENT;
  client->connected = 0;
  for (i = 0u; i < client->capacity; ++i) {
    if (client->pending[i].active) {
      client_complete(client, &client->pending[i], HA_ERR_DISCONNECTED, NULL, 0u);
    }
  }
  return HA_OK;
}

uint32_t ha_client_pending_count(const ha_client_t *client) {
  return client == NULL ? 0u : client->pending_count;
}

void ha_client_destroy(ha_client_t *client) {
  ha_allocator_t allocator;
  if (client == NULL) return;
  (void)ha_client_disconnect(client);
  allocator = client->allocator;
  allocator.free(allocator.user_data, client->pending);
  allocator.free(allocator.user_data, client);
}
