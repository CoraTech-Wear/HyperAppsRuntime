#ifndef HYPERAPPS_NATIVE_HAR_H
#define HYPERAPPS_NATIVE_HAR_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HA_NATIVE_HAR_APP_ID_MAX 63u
#define HA_NATIVE_HAR_COMPONENT_ID_MAX 63u
#define HA_NATIVE_HAR_VERSION_MAX 31u
#define HA_NATIVE_HAR_EXECUTABLE_MAX 255u
#define HA_NATIVE_HAR_DIGEST_SIZE 64u
#define HA_NATIVE_HAR_PERMISSION_MAX 63u
#define HA_NATIVE_HAR_MAX_PERMISSIONS 32u

typedef struct ha_native_har_permission {
  char name[HA_NATIVE_HAR_PERMISSION_MAX + 1u];
  uint8_t active;
} ha_native_har_permission_t;

typedef struct ha_native_har_manifest {
  char app_id[HA_NATIVE_HAR_APP_ID_MAX + 1u];
  char component_id[HA_NATIVE_HAR_COMPONENT_ID_MAX + 1u];
  char version[HA_NATIVE_HAR_VERSION_MAX + 1u];
  char executable[HA_NATIVE_HAR_EXECUTABLE_MAX + 1u];
  char digest[HA_NATIVE_HAR_DIGEST_SIZE + 1u];
  uint16_t abi_major;
  uint16_t abi_minor;
  ha_native_har_permission_t permissions[HA_NATIVE_HAR_MAX_PERMISSIONS];
  uint8_t active;
} ha_native_har_manifest_t;

typedef struct ha_native_har_manager {
  char install_root[512];
  ha_native_har_manifest_t *manifests;
  size_t capacity;
  uint32_t trusted_uid;
  uint8_t initialized;
} ha_native_har_manager_t;

HA_API ha_status_t ha_native_har_manager_init(
    ha_native_har_manager_t *manager,
    ha_native_har_manifest_t *manifests,
    size_t capacity,
    const char *install_root,
    uint32_t trusted_uid);

HA_API ha_status_t ha_native_har_load_manifest(
    const char *package_dir,
    ha_native_har_manifest_t *out_manifest);

HA_API ha_status_t ha_native_har_install(
    ha_native_har_manager_t *manager,
    const char *package_dir,
    ha_native_har_manifest_t *out_manifest);

HA_API ha_status_t ha_native_har_update(
    ha_native_har_manager_t *manager,
    const char *package_dir,
    ha_native_har_manifest_t *out_manifest);

HA_API ha_status_t ha_native_har_find(
    const ha_native_har_manager_t *manager,
    const char *app_id,
    ha_native_har_manifest_t *out_manifest);

HA_API ha_status_t ha_native_har_register_loaded(
    ha_native_har_manager_t *manager,
    const ha_native_har_manifest_t *manifest);

HA_API ha_status_t ha_native_har_uninstall(
    ha_native_har_manager_t *manager,
    const char *app_id);

#ifdef __cplusplus
}
#endif
#endif
