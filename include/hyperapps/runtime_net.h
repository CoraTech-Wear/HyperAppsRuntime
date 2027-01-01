#ifndef HYPERAPPS_RUNTIME_NET_H
#define HYPERAPPS_RUNTIME_NET_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ha_net_response {
  uint16_t http_status;
  char *body;
  size_t body_capacity;
  size_t body_size;
} ha_net_response_t;

HA_API ha_status_t ha_net_http_request(
    const char *method,
    const char *url,
    const char *request_body,
    size_t request_body_size,
    uint32_t timeout_ms,
    ha_net_response_t *response);

#ifdef __cplusplus
}
#endif
#endif
