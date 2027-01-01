#include "hyperapps/launch_registry.h"

#include <assert.h>
#include <string.h>

int main(void) {
  ha_launch_registry_t registry;
  ha_launch_entry_t entries[2];
  ha_broker_registration_t registration;
  uint8_t nonce[HA_BROKER_LAUNCH_NONCE_SIZE] = {1u};
  const char *trusted = NULL;
  memset(&registration, 0, sizeof(registration));
  assert(ha_launch_registry_init(&registry, entries, 2u) == HA_OK);
  assert(ha_launch_registry_init(&registry, entries,
      SIZE_MAX / sizeof(entries[0]) + 1u) == HA_ERR_INVALID_ARGUMENT);
  assert(ha_launch_registry_record(&registry, "reader.app", 42u, nonce, 7u) == HA_OK);
  memcpy(registration.app_id, "reader.app", sizeof("reader.app"));
  registration.child_pid = 42u;
  memcpy(registration.launch_nonce, nonce, sizeof(nonce));
  assert(ha_launch_registry_match(&registry, &registration, 8u, &trusted) == HA_ERR_PERMISSION);
  /* A failed FD adoption can abort the reservation and retry safely. */
  assert(ha_launch_registry_begin_match(&registry, &registration, 7u, &trusted) == HA_OK);
  assert(strcmp(trusted, "reader.app") == 0);
  assert(ha_launch_registry_begin_match(&registry, &registration, 7u, &trusted) == HA_ERR_PERMISSION);
  assert(ha_launch_registry_abort_match(&registry, &registration, 7u) == HA_OK);
  assert(ha_launch_registry_begin_match(&registry, &registration, 7u, &trusted) == HA_OK);
  assert(ha_launch_registry_commit_match(&registry, &registration, 7u) == HA_OK);
  assert(ha_launch_registry_bind_slot(&registry, &registration, 7u, 0u) == HA_OK);
  assert(ha_launch_registry_bind_slot(&registry, &registration, 7u, 1u) == HA_ERR_PERMISSION);
  assert(ha_launch_registry_unbind_slot(&registry, 0u) == HA_OK);
  assert(ha_launch_registry_unbind_slot(&registry, 0u) == HA_ERR_NOT_FOUND);
  assert(ha_launch_registry_match(&registry, &registration, 7u, &trusted) == HA_ERR_PERMISSION);
  /* Public callers may construct the registration directly; reject an
   * unterminated app_id before any string comparison. */
  memset(registration.app_id, 'x', sizeof(registration.app_id));
  assert(ha_launch_registry_begin_match(&registry, &registration, 7u, &trusted) == HA_ERR_PERMISSION);
  memcpy(registration.app_id, "reader.app", sizeof("reader.app"));
  assert(ha_launch_registry_revoke_pid(&registry, 42u) == 1u);
  assert(ha_launch_registry_match(&registry, &registration, 7u, &trusted) == HA_ERR_PERMISSION);
  assert(ha_launch_registry_record(&registry, "reader.app", 43u, nonce, 9u) == HA_OK);
  assert(ha_launch_registry_revoke_epoch(&registry, 9u) == 1u);
  assert(ha_launch_registry_record(&registry, "../bad", 44u, nonce, 10u) == HA_ERR_INVALID_ARGUMENT);
  return 0;
}
