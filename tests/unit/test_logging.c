#include "hyperapps/runtime_logging.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
  ha_log_context_t context;
  ha_log_record_t records[3];
  ha_log_record_t record;
  assert(ha_log_init(&context, records, 3u) == HA_OK);
  assert(ha_log_write(&context, 100u, HA_LOG_INFO, "demo.app",
                      "demo.module", 0, "started") == HA_OK);
  assert(ha_log_read(&context, 0u, &record) == HA_OK);
  assert(record.timestamp_ms == 100u);
  assert(record.level == HA_LOG_INFO);
  assert(strcmp(record.app_id, "demo.app") == 0);
  assert(strcmp(record.message, "started") == 0);
  assert(ha_log_write(&context, 101u, HA_LOG_ERROR, "demo.app",
                      "demo.module", -7, "io failed") == HA_OK);
  assert(ha_log_read(&context, 1u, &record) == HA_OK);
  assert(record.error_code == -7);
  assert(ha_log_write(&context, 102u, HA_LOG_WARN, "demo.app",
                      "demo.module", 0, "wrapped") == HA_OK);
  assert(ha_log_write(&context, 103u, HA_LOG_DEBUG, "demo.app",
                      "demo.module", 0, "overflow") == HA_OK);
  assert(ha_log_read(&context, 0u, &record) == HA_OK);
  assert(strcmp(record.message, "overflow") == 0);
  assert(ha_log_read(&context, 3u, &record) == HA_ERR_INVALID_ARGUMENT);
  puts("Runtime logging tests passed");
  return 0;
}
