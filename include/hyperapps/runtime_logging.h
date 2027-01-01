#ifndef HYPERAPPS_RUNTIME_LOGGING_H
#define HYPERAPPS_RUNTIME_LOGGING_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ha_log_level {
  HA_LOG_DEBUG = 10,
  HA_LOG_INFO = 20,
  HA_LOG_WARN = 30,
  HA_LOG_ERROR = 40
} ha_log_level_t;

typedef struct ha_log_record {
  uint64_t timestamp_ms;
  int32_t error_code;
  char app_id[64];
  char module_id[64];
  char message[256];
  ha_log_level_t level;
  uint8_t active;
} ha_log_record_t;

typedef struct ha_log_context {
  ha_log_record_t *records;
  size_t capacity;
  size_t write_index;
  uint8_t initialized;
} ha_log_context_t;

HA_API ha_status_t ha_log_init(
    ha_log_context_t *context,
    ha_log_record_t *records,
    size_t capacity);

HA_API ha_status_t ha_log_write(
    ha_log_context_t *context,
    uint64_t timestamp_ms,
    ha_log_level_t level,
    const char *app_id,
    const char *module_id,
    int32_t error_code,
    const char *message);

HA_API ha_status_t ha_log_read(
    const ha_log_context_t *context,
    size_t index,
    ha_log_record_t *out_record);

#ifdef __cplusplus
}
#endif
#endif
