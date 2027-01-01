#include "hyperapps/module_router.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

static ha_status_t authorize(void *context, const char *caller,
    const char *provider, const char *interface_id, const char *method_id) {
  unsigned *calls = (unsigned *)context;
  ++*calls;
  if (strcmp(caller, "org.example.client") != 0 ||
      strcmp(provider, "org.example.provider") != 0 ||
      strcmp(interface_id, "org.example.codec") != 0 ||
      strcmp(method_id, "decode") != 0) return HA_ERR_PERMISSION;
  return HA_OK;
}

static void completion(void *user_data, ha_module_request_id_t request_id,
                       const ha_module_result_t *result) {
  (void)user_data; (void)request_id; (void)result;
}

int main(void) {
  ha_module_router_t router;
  ha_module_route_t storage[4], route, alternate, resolved;
  ha_module_call_t call;
  unsigned authorization_calls = 0u;
  memset(&route, 0, sizeof(route));
  strcpy(route.provider_app_id, "org.example.provider");
  strcpy(route.interface_id, "org.example.codec");
  strcpy(route.method_id, "decode");
  route.interface_major = 1u;
  route.interface_minor = 2u;
  route.registered = 1u;

  assert(ha_module_router_init(&router, storage, 4u, authorize,
                               &authorization_calls) == HA_OK);
  assert(ha_module_router_register(&router, &route) == HA_OK);
  assert(ha_module_router_register(&router, &route) == HA_ERR_BUSY);

  memset(&call, 0, sizeof(call));
  call.struct_size = (uint32_t)sizeof(call);
  call.interface_id = "org.example.codec";
  call.interface_id_size = (uint32_t)strlen(call.interface_id);
  call.interface_major = 1u;
  call.interface_minor_min = 1u;
  call.method_id = "decode";
  call.method_id_size = (uint32_t)strlen(call.method_id);
  call.completion = completion;
  assert(ha_module_router_resolve(&router, "org.example.client", &call,
                                  &resolved) == HA_OK);
  assert(resolved.interface_minor == 2u);
  assert(authorization_calls == 1u);

  assert(ha_module_router_resolve(&router, "org.example.other", &call,
                                  &resolved) == HA_ERR_PERMISSION);
  assert(authorization_calls == 2u);
  call.interface_minor_min = 3u;
  assert(ha_module_router_resolve(&router, "org.example.client", &call,
                                  &resolved) == HA_ERR_NOT_FOUND);

  /* A valid length-delimited identifier is not required to have a NUL byte.
   * The router must compare by length and never pass it to strcmp().
   */
  {
    char *unterminated = (char *)malloc(4u);
    assert(unterminated != NULL);
    memcpy(unterminated, "abcd", 4u);
    call.interface_id = unterminated;
    call.interface_id_size = 4u;
    call.interface_minor_min = 1u;
    memset(&resolved, 0xa5, sizeof(resolved));
    assert(ha_module_router_resolve(&router, "org.example.client", &call,
                                    &resolved) == HA_ERR_NOT_FOUND);
    {
      ha_module_route_t zero_route;
      memset(&zero_route, 0, sizeof(zero_route));
      assert(memcmp(&resolved, &zero_route, sizeof(resolved)) == 0);
    }
    free(unterminated);
    call.interface_id = "org.example.codec";
    call.interface_id_size = (uint32_t)strlen(call.interface_id);
  }

  /* Equal-best providers are rejected rather than selected by insertion order. */
  memset(&alternate, 0, sizeof(alternate));
  strcpy(alternate.provider_app_id, "org.example.provider2");
  strcpy(alternate.interface_id, "org.example.codec");
  strcpy(alternate.method_id, "decode");
  alternate.interface_major = 1u;
  alternate.interface_minor = 2u;
  alternate.registered = 1u;
  assert(ha_module_router_register(&router, &alternate) == HA_OK);
  call.interface_minor_min = 1u;
  assert(ha_module_router_resolve(&router, "org.example.client", &call,
                                  &resolved) == HA_ERR_BUSY);
  assert(authorization_calls == 2u);

  assert(ha_module_router_unregister_provider(&router,
      "org.example.provider2") == HA_OK);
  assert(ha_module_router_resolve(&router, "org.example.client", &call,
                                  &resolved) == HA_OK);
  assert(authorization_calls == 3u);
  assert(ha_module_router_unregister_provider(&router,
      "org.example.provider") == HA_OK);
  assert(ha_module_router_unregister_provider(&router,
      "org.example.provider") == HA_ERR_NOT_FOUND);
  return 0;
}
