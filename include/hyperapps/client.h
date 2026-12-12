#ifndef HYPERAPPS_CLIENT_H
#define HYPERAPPS_CLIENT_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ha_client ha_client_t;

typedef void (*ha_client_response_fn)(void *user_data,
                                      uint64_t request_id,
                                      ha_status_t status,
                                      const char *response_json,
                                      size_t response_size);

/*
 * send_request must enqueue/transmit the request without blocking for its
 * response. params_json is a complete JSON value (object/array/scalar).
 * The adapter owns JSON envelope serialization and HAIP socket I/O.
 */
typedef ha_status_t (*ha_client_send_fn)(void *user_data,
                                         uint64_t request_id,
                                         const char *service_id,
                                         const char *method,
                                         const char *params_json,
                                         size_t params_size);
typedef ha_status_t (*ha_client_cancel_fn)(void *user_data,
                                           uint64_t request_id);

typedef struct ha_client_config {
  uint32_t struct_size;
  uint32_t abi_version;
  const ha_allocator_t *allocator;
  uint32_t max_pending_requests;
  uint32_t reserved;
  void *transport_user_data;
  ha_client_send_fn send_request;
  ha_client_cancel_fn cancel_request;
} ha_client_config_t;

#define HA_CLIENT_MAX_PENDING_REQUESTS 1024u

#define HA_CLIENT_CONFIG_INIT { (uint32_t)sizeof(ha_client_config_t), HA_ABI_VERSION, NULL, 32u, 0u, NULL, NULL, NULL }

HA_API ha_status_t ha_client_create(const ha_client_config_t *config,
                                    ha_client_t **out_client);
HA_API ha_status_t ha_client_set_connected(ha_client_t *client, int connected);
HA_API ha_status_t ha_client_request(ha_client_t *client,
                                     const char *service_id,
                                     const char *method,
                                     const char *params_json,
                                     size_t params_size,
                                     ha_client_response_fn callback,
                                     void *user_data,
                                     uint64_t *out_request_id);
/* Feed a decoded HAIP response on the client's owner thread. */
HA_API ha_status_t ha_client_deliver_response(ha_client_t *client,
                                              uint64_t request_id,
                                              ha_status_t status,
                                              const char *response_json,
                                              size_t response_size);
HA_API ha_status_t ha_client_cancel(ha_client_t *client, uint64_t request_id);
HA_API ha_status_t ha_client_disconnect(ha_client_t *client);
HA_API uint32_t ha_client_pending_count(const ha_client_t *client);
HA_API void ha_client_destroy(ha_client_t *client);

#ifdef __cplusplus
}
#endif
#endif
