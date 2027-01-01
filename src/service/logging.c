#include "hyperapps/runtime_logging.h"

#include <string.h>

static int log_valid_id(const char *value) {
  size_t i;
  if (value == NULL || value[0] == '\0') return 0;
  for (i = 0u; value[i] != '\0'; ++i) {
    unsigned char c = (unsigned char)value[i];
    if (i >= 63u ||
        !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) return 0;
  }
  return i != 0u;
}

ha_status_t ha_log_init(ha_log_context_t *context,
                        ha_log_record_t *records,
                        size_t capacity) {
  if (context == NULL || records == NULL || capacity == 0u ||
      capacity > SIZE_MAX / sizeof(*records)) return HA_ERR_INVALID_ARGUMENT;
  memset(context, 0, sizeof(*context));
  memset(records, 0, capacity * sizeof(*records));
  context->records = records;
  context->capacity = capacity;
  context->initialized = 1u;
  return HA_OK;
}

ha_status_t ha_log_write(ha_log_context_t *context,
                         uint64_t timestamp_ms,
                         ha_log_level_t level,
                         const char *app_id,
                         const char *module_id,
                         int32_t error_code,
                         const char *message) {
  ha_log_record_t *record;
  size_t message_length;
  if (context == NULL || context->initialized == 0u ||
      (level != HA_LOG_DEBUG && level != HA_LOG_INFO &&
       level != HA_LOG_WARN && level != HA_LOG_ERROR) ||
      !log_valid_id(app_id) || !log_valid_id(module_id) ||
      message == NULL) return HA_ERR_INVALID_ARGUMENT;
  message_length = strlen(message);
  if (message_length >= sizeof(((ha_log_record_t *)0)->message)) return HA_ERR_INVALID_ARGUMENT;
  record = &context->records[context->write_index];
  memset(record, 0, sizeof(*record));
  record->timestamp_ms = timestamp_ms;
  record->level = level;
  record->error_code = error_code;
  (void)strncpy(record->app_id, app_id, sizeof(record->app_id) - 1u);
  (void)strncpy(record->module_id, module_id, sizeof(record->module_id) - 1u);
  (void)strncpy(record->message, message, sizeof(record->message) - 1u);
  record->active = 1u;
  context->write_index = (context->write_index + 1u) % context->capacity;
  return HA_OK;
}

ha_status_t ha_log_read(const ha_log_context_t *context,
                        size_t index,
                        ha_log_record_t *out_record) {
  if (context == NULL || context->initialized == 0u ||
      out_record == NULL || index >= context->capacity) return HA_ERR_INVALID_ARGUMENT;
  if (context->records[index].active == 0u) return HA_ERR_NOT_FOUND;
  *out_record = context->records[index];
  return HA_OK;
}
