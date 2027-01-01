#include "hyperapps/runtime_net.h"

#include <assert.h>
#include <stdio.h>

int main(void) {
  char body[128];
  ha_net_response_t response;
  response.body = body;
  response.body_capacity = sizeof(body);
  response.body_size = 0u;
  response.http_status = 0u;
  assert(ha_net_http_request("GET", "https://example.invalid/",
                             NULL, 0u, 100u, &response) == HA_ERR_NOT_SUPPORTED);
  assert(ha_net_http_request("GET", "ftp://example.invalid/",
                             NULL, 0u, 100u, &response) == HA_ERR_INVALID_ARGUMENT);
  puts("Runtime NetKit boundary tests passed");
  return 0;
}
