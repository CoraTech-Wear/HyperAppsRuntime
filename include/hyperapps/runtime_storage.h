#ifndef HYPERAPPS_RUNTIME_STORAGE_H
#define HYPERAPPS_RUNTIME_STORAGE_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ha_storage_scope {
  HA_STORAGE_PRIVATE = 1,
  HA_STORAGE_SHARED = 2,
  HA_STORAGE_TEMP = 3,
  HA_STORAGE_CONFIG = 4,
  HA_STORAGE_PERSISTENT = 5
} ha_storage_scope_t;

typedef struct ha_storage_context {
  char root_dir[512];
  uint32_t trusted_uid;
  uint8_t initialized;
} ha_storage_context_t;

HA_API ha_status_t ha_storage_init(
    ha_storage_context_t *context,
    const char *root_dir,
    uint32_t trusted_uid);

HA_API ha_status_t ha_storage_write(
    ha_storage_context_t *context,
    const char *app_id,
    ha_storage_scope_t scope,
    const char *relative_name,
    const void *data,
    size_t size);

HA_API ha_status_t ha_storage_read(
    ha_storage_context_t *context,
    const char *app_id,
    ha_storage_scope_t scope,
    const char *relative_name,
    void *data,
    size_t capacity,
    size_t *out_size);

HA_API ha_status_t ha_storage_remove(
    ha_storage_context_t *context,
    const char *app_id,
    ha_storage_scope_t scope,
    const char *relative_name);

#ifdef __cplusplus
}
#endif
#endif
