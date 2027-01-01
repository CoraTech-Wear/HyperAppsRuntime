#define _POSIX_C_SOURCE 200809L
#include "hyperapps/native_sdk.h"

#include "hyperapps/runtime_logging.h"

#include <stdint.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

static ha_log_context_t g_sdk_logs;
static ha_log_record_t g_sdk_log_records[64];
static ha_storage_context_t g_sdk_storage;

ha_status_t ha_native_sdk_log(const char *app_id,
                              const char *module_id,
                              int32_t error_code,
                              const char *message) {
  struct timespec now;
  uint64_t timestamp_ms = 0u;
  if (g_sdk_logs.initialized == 0u) {
    if (ha_log_init(&g_sdk_logs, g_sdk_log_records,
                    sizeof(g_sdk_log_records) / sizeof(g_sdk_log_records[0])) != HA_OK)
      return HA_ERR_INTERNAL;
  }
  if (clock_gettime(CLOCK_MONOTONIC, &now) == 0 && now.tv_sec >= 0) {
    timestamp_ms = (uint64_t)now.tv_sec * UINT64_C(1000) +
                   (uint64_t)now.tv_nsec / UINT64_C(1000000);
  }
  return ha_log_write(&g_sdk_logs, timestamp_ms, HA_LOG_INFO,
                      app_id, module_id, error_code, message);
}

ha_status_t ha_native_sdk_storage_write(const char *app_id,
                                        ha_storage_scope_t scope,
                                        const char *relative_name,
                                        const void *data,
                                        size_t size) {
  const char *root = getenv("CORAP_RUNTIME_STORAGE_ROOT");
  if (root == NULL) return HA_ERR_NOT_SUPPORTED;
  if (g_sdk_storage.initialized == 0u) {
    if (ha_storage_init(&g_sdk_storage, root,
                        (uint32_t)geteuid()) != HA_OK)
      return HA_ERR_PERMISSION;
  }
  return ha_storage_write(&g_sdk_storage, app_id, scope,
                          relative_name, data, size);
}
