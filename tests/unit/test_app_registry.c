#include "hyperapps/app_registry.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void fill_record(ha_app_record_t *record, const char *id,
                        uint32_t uid, uint32_t gid) {
  memset(record, 0, sizeof(*record));
  (void)strncpy(record->app_id, id, HA_APP_REGISTRY_ID_MAX);
  (void)strcpy(record->package_digest,
      "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef");
  (void)strcpy(record->manifest_digest,
      "abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789");
  record->uid = uid;
  record->gid = gid;
  record->enabled = 1u;
}

int main(void) {
  ha_app_registry_t registry;
  ha_app_record_t records[4];
  ha_app_record_t first;
  ha_app_record_t second;
  ha_app_record_t found;
  char app_id[HA_APP_REGISTRY_ID_MAX + 1u];

  assert(ha_app_registry_init(&registry, records, 4u) == HA_OK);

  fill_record(&first, "bad id", 9u, 9u);
  assert(ha_app_registry_register(&registry, &first) == HA_ERR_INVALID_ARGUMENT);
  fill_record(&first, "short-digest", 9u, 9u);
  first.package_digest[12] = '\0';
  assert(ha_app_registry_register(&registry, &first) == HA_ERR_INVALID_ARGUMENT);
  fill_record(&first, "long-digest", 9u, 9u);
  /* 65 hex bytes with no NUL terminator: over-long digest must be rejected
   * without writing past the 65-byte field (indexes 0..64). */
  memset(first.package_digest, '0', sizeof(first.package_digest));
  assert(ha_app_registry_register(&registry, &first) == HA_ERR_INVALID_ARGUMENT);

  fill_record(&first, "hyperbili", 1001u, 1001u);
  assert(ha_app_registry_register(&registry, &first) == HA_OK);
  assert(ha_app_registry_resolve_peer(&registry, 1001u, 1001u, app_id) == HA_OK);
  assert(strcmp(app_id, "hyperbili") == 0);
  assert(ha_app_registry_find(&registry, "hyperbili", &found) == HA_OK);
  assert(strcmp(found.package_digest, first.package_digest) == 0);

  fill_record(&second, "readex", 1002u, 1002u);
  assert(ha_app_registry_register(&registry, &second) == HA_OK);
  assert(ha_app_registry_resolve_peer(&registry, 1002u, 1002u, app_id) == HA_OK);
  assert(strcmp(app_id, "readex") == 0);

  fill_record(&second, "player", 1001u, 1001u);
  assert(ha_app_registry_register(&registry, &second) == HA_OK);
  assert(ha_app_registry_resolve_peer(&registry, 1001u, 1001u, app_id) == HA_ERR_PERMISSION);
  assert(app_id[0] == '\0');

  assert(ha_app_registry_set_enabled(&registry, "player", 0u) == HA_OK);
  assert(ha_app_registry_resolve_peer(&registry, 1001u, 1001u, app_id) == HA_OK);
  assert(strcmp(app_id, "hyperbili") == 0);
  assert(ha_app_registry_set_enabled(&registry, "hyperbili", 0u) == HA_OK);
  assert(ha_app_registry_resolve_peer(&registry, 1001u, 1001u, app_id) == HA_ERR_NOT_FOUND);

  puts("App registry tests passed");
  return 0;
}
