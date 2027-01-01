#ifndef HYPERAPPS_APP_REGISTRY_LOADER_H
#define HYPERAPPS_APP_REGISTRY_LOADER_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/app_registry.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * HyperApps App Registry on-disk format v1.
 *
 * The file is an installer-owned, fixed-layout text file:
 *
 *   HAREG 1
 *   APP <app_id> <uid> <gid> <enabled> <package_digest> <manifest_digest>
 *   COMPONENT <app_id> <component_id>
 *   END <app_count> <component_count>
 *
 * All tokens are separated by exactly one ASCII space and lines end with LF.
 * APP records are unique by app_id. COMPONENT lines must follow the APP line
 * they refer to and (app_id, component_id) pairs are unique. END must be the
 * final line and its counts must match the parsed records. Any deviation
 * rejects the whole file.
 */
#define HA_APP_REGISTRY_FORMAT_VERSION 1u
#define HA_APP_REGISTRY_MAX_FILE_SIZE (64u * 1024u)
#define HA_APP_REGISTRY_MAX_LINE_SIZE 256u
#define HA_APP_REGISTRY_MAX_RECORDS 64u
#define HA_APP_REGISTRY_MAX_COMPONENTS 128u
#define HA_APP_COMPONENT_ID_MAX 63u
#define HA_APP_REGISTRY_FILE_NAME_MAX 127u

typedef struct ha_app_component {
  char app_id[HA_APP_REGISTRY_ID_MAX + 1u];
  char component_id[HA_APP_COMPONENT_ID_MAX + 1u];
} ha_app_component_t;

/*
 * Load and validate a registry file from a trusted root directory.
 *
 * root_dir must be an absolute path to a directory owned by trusted_uid with
 * no group/other write permission (0700 recommended). file_name must be a
 * single safe path component (1..HA_APP_REGISTRY_FILE_NAME_MAX chars from
 * [A-Za-z0-9._-], not "." or ".."). The file is opened with O_NOFOLLOW below
 * a directory fd, must be a regular file owned by trusted_uid with no
 * group/other write permission (0600 recommended), and must not exceed
 * HA_APP_REGISTRY_MAX_FILE_SIZE.
 *
 * The file is read from one file descriptor into the caller-owned scratch
 * buffer, then parsed strictly. scratch_capacity must cover the file size.
 * On success the registry is initialized over records, components are stored
 * and the counts are written. On any failure registry, records, components
 * and both counts are left zeroed (registry.initialized == 0), so a caller
 * cannot observe a partially trusted registry. The caller must not pass an
 * already-in-use registry/record/component storage to this function.
 *
 * This function verifies file format, ownership, file type and permissions.
 * It does not verify package signatures, install packages, authenticate the
 * installer process, or decide which directory/UID to trust.
 */
HA_API ha_status_t ha_app_registry_load_file(
    const char *root_dir,
    const char *file_name,
    uint32_t trusted_uid,
    ha_app_registry_t *registry,
    ha_app_record_t *records,
    size_t record_capacity,
    ha_app_component_t *components,
    size_t component_capacity,
    size_t *out_app_count,
    size_t *out_component_count,
    uint8_t *scratch,
    size_t scratch_capacity);

#ifdef __cplusplus
}
#endif
#endif
