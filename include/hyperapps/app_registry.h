#ifndef HYPERAPPS_APP_REGISTRY_H
#define HYPERAPPS_APP_REGISTRY_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HA_APP_REGISTRY_ID_MAX 63u
#define HA_APP_REGISTRY_DIGEST_HEX_SIZE 64u

typedef struct ha_app_record {
  char app_id[HA_APP_REGISTRY_ID_MAX + 1u];
  char package_digest[HA_APP_REGISTRY_DIGEST_HEX_SIZE + 1u];
  char manifest_digest[HA_APP_REGISTRY_DIGEST_HEX_SIZE + 1u];
  uint32_t uid;
  uint32_t gid;
  uint8_t enabled;
  uint8_t registered;
} ha_app_record_t;

typedef struct ha_app_registry {
  ha_app_record_t *records;
  size_t capacity;
  uint8_t initialized;
} ha_app_registry_t;

/* Caller owns records for the registry lifetime. Owner-thread-only API. */
HA_API ha_status_t ha_app_registry_init(
    ha_app_registry_t *registry, ha_app_record_t *records, size_t capacity);

/* Register verified installer metadata. Digests are 64 lowercase/uppercase hex chars. */
HA_API ha_status_t ha_app_registry_register(
    ha_app_registry_t *registry, const ha_app_record_t *record);

/* Disable an app without deleting its package metadata. */
HA_API ha_status_t ha_app_registry_set_enabled(
    ha_app_registry_t *registry, const char *app_id, uint8_t enabled);

/* Resolve only an unambiguous enabled UID/GID mapping; ambiguous shared UIDs fail closed. */
HA_API ha_status_t ha_app_registry_resolve_peer(
    const ha_app_registry_t *registry, uint32_t uid, uint32_t gid,
    char out_app_id[HA_APP_REGISTRY_ID_MAX + 1u]);

HA_API ha_status_t ha_app_registry_find(
    const ha_app_registry_t *registry, const char *app_id,
    ha_app_record_t *out_record);

#ifdef __cplusplus
}
#endif
#endif
