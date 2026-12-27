#include "hyperapps/module_abi.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>

static void test_completion(void *user_data, ha_module_request_id_t request_id,
                            const ha_module_result_t *result)
{
  (void)user_data;
  (void)request_id;
  (void)result;
}
#include <string.h>

static void completion(void *user_data, ha_module_request_id_t request_id,
                       const ha_module_result_t *result) {
  (void)user_data; (void)request_id; (void)result;
}

int main(void) {
  ha_module_value_t value;
  ha_module_call_t call;
  const char interface_id[] = "org.example.decoder";
  const char method_id[] = "decode";
  const unsigned char invalid_utf8[] = {0xc0u, 0x80u};

  assert(HA_MODULE_ABI_VERSION_1 == 1u);
  assert(sizeof(ha_module_request_id_t) == sizeof(uint64_t));
  assert(sizeof(ha_module_data_handle_t) == sizeof(uint64_t));
  assert(HA_MODULE_EVENT_NOTIFICATION == 1);
  assert(HA_MODULE_EVENT_PROVIDER_STOPPING == 4);
  assert(HA_MODULE_ABI_V1_SYMBOL[0] == 'h');
  assert(HA_MODULE_VALUE_NULL == 0);
  assert(HA_MODULE_VALUE_HANDLE == 7);
  assert(offsetof(ha_module_client_api_v1_t, abi_version) == sizeof(uint32_t));
  assert(offsetof(ha_module_call_t, interface_id) >= sizeof(uint32_t));
  assert(HA_MODULE_VALUE_MAX_COUNT == 64u);

  memset(&value, 0, sizeof(value));
  value.struct_size = (uint32_t)sizeof(value);
  value.type = HA_MODULE_VALUE_UTF8;
  value.as.utf8.data = "hello";
  value.as.utf8.size = 5u;
  assert(ha_module_value_validate(&value) == HA_OK);
  value.type = HA_MODULE_VALUE_BOOL;
  value.as.boolean_value = 2u;
  assert(ha_module_value_validate(&value) == HA_ERR_INVALID_ARGUMENT);
  value.type = HA_MODULE_VALUE_UTF8;
  value.as.utf8.data = (const char *)invalid_utf8;
  value.as.utf8.size = (uint32_t)sizeof(invalid_utf8);
  assert(ha_module_value_validate(&value) == HA_ERR_INVALID_ARGUMENT);
  value.type = 99u;
  assert(ha_module_value_validate(&value) == HA_ERR_INVALID_ARGUMENT);

  memset(&call, 0, sizeof(call));
  call.struct_size = (uint32_t)sizeof(call);
  call.interface_id = interface_id;
  call.interface_id_size = (uint32_t)strlen(interface_id);
  call.interface_major = 1u;
  call.method_id = method_id;
  call.method_id_size = (uint32_t)strlen(method_id);
  call.completion = completion;
  assert(ha_module_call_validate(&call) == HA_OK);
  call.completion = NULL;
  assert(ha_module_call_validate(&call) == HA_ERR_INVALID_ARGUMENT);
  return 0;
}
