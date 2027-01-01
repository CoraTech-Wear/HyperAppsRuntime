#ifndef HYPERAPPS_NATIVE_SDK_H
#define HYPERAPPS_NATIVE_SDK_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/runtime.h"
#include "hyperapps/runtime_storage.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HA_NATIVE_SDK_ABI_MAJOR 1u
#define HA_NATIVE_SDK_ABI_MINOR 0u

typedef int (*ha_native_app_entry_fn)(int argc, char **argv);

HA_API ha_status_t ha_native_sdk_log(
    const char *app_id,
    const char *module_id,
    int32_t error_code,
    const char *message);

HA_API ha_status_t ha_native_sdk_storage_write(
    const char *app_id,
    ha_storage_scope_t scope,
    const char *relative_name,
    const void *data,
    size_t size);

#ifdef __cplusplus
}
#endif
#endif
