#include "hyperapps/service_policy.h"

#include <assert.h>
#include <stdio.h>

int main(void) {
  ha_service_policy_t policy;
  ha_service_permission_t entries[3];
  assert(ha_service_policy_init(&policy, entries, 3u) == HA_OK);
  assert(ha_service_policy_authorize(&policy, "org.example.reader",
      "runtime.files", "read") == HA_ERR_PERMISSION);
  assert(ha_service_policy_grant(&policy, "org.example.reader",
      "runtime.files", "read") == HA_OK);
  assert(ha_service_policy_authorize(&policy, "org.example.reader",
      "runtime.files", "read") == HA_OK);
  assert(ha_service_policy_authorize(&policy, "org.example.reader",
      "runtime.files", "write") == HA_ERR_PERMISSION);
  assert(ha_service_policy_authorize(&policy, "org.example.other",
      "runtime.files", "read") == HA_ERR_PERMISSION);
  assert(ha_service_policy_grant(&policy, "org.example.reader",
      "runtime.files", "read") == HA_ERR_BUSY);
  assert(ha_service_policy_revoke(&policy, "org.example.reader",
      "runtime.files", "read") == HA_OK);
  assert(ha_service_policy_authorize(&policy, "org.example.reader",
      "runtime.files", "read") == HA_ERR_PERMISSION);
  assert(ha_service_policy_revoke(&policy, "org.example.reader",
      "runtime.files", "read") == HA_ERR_NOT_FOUND);
  puts("Runtime service policy tests passed");
  return 0;
}
