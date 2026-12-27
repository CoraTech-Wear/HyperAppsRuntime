#include "hyperapps/module_abi.h"

#include <assert.h>
#include <stddef.h>

int main(void)
{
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
  return 0;
}