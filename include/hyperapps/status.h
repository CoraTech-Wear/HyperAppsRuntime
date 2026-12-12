#ifndef HYPERAPPS_STATUS_H
#define HYPERAPPS_STATUS_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define HA_ABI_VERSION_MAJOR 0u
#define HA_ABI_VERSION_MINOR 1u
#define HA_ABI_VERSION ((HA_ABI_VERSION_MAJOR << 16) | HA_ABI_VERSION_MINOR)
typedef int32_t ha_status_t;
enum {
  HA_OK = 0,
  HA_ERR_INVALID_ARGUMENT = -1,
  HA_ERR_NOT_SUPPORTED = -2,
  HA_ERR_NO_MEMORY = -3,
  HA_ERR_BUSY = -4,
  HA_ERR_TIMEOUT = -5,
  HA_ERR_PERMISSION = -6,
  HA_ERR_IO = -7,
  HA_ERR_INTERNAL = -8,
  HA_ERR_BAD_STATE = -9,
  HA_ERR_ABI_MISMATCH = -10,\n  HA_ERR_LIMIT = -11,\n  HA_ERR_NOT_FOUND = -12,\n  HA_ERR_CANCELLED = -13,\n  HA_ERR_DISCONNECTED = -14
};
#ifdef __cplusplus
}
#endif
#endif
