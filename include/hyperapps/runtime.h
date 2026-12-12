#ifndef HYPERAPPS_RUNTIME_H
#define HYPERAPPS_RUNTIME_H
#include <stdint.h>
#include "hyperapps/status.h"
#include "hyperapps/allocator.h"
#if defined(_WIN32) && defined(HA_BUILD_SHARED)
# ifdef hyperapps_runtime_EXPORTS
#  define HA_API __declspec(dllexport)
# else
#  define HA_API __declspec(dllimport)
# endif
#elif defined(__GNUC__) && defined(HA_BUILD_SHARED)
# define HA_API __attribute__((visibility("default")))
#else
# define HA_API
#endif
#ifdef __cplusplus
extern "C" {
#endif
typedef struct ha_runtime ha_runtime_t;
typedef enum ha_runtime_state {
  HA_RUNTIME_CREATED = 0,
  HA_RUNTIME_RUNNING = 1,
  HA_RUNTIME_STOPPED = 2
} ha_runtime_state_t;
typedef struct ha_runtime_config {
  uint32_t struct_size;
  uint32_t abi_version;
  uint32_t flags;
  uint32_t reserved;
  const ha_allocator_t *allocator;
} ha_runtime_config_t;
#define HA_RUNTIME_CONFIG_INIT { (uint32_t)sizeof(ha_runtime_config_t), HA_ABI_VERSION, 0u, 0u, 0 }
HA_API ha_status_t ha_runtime_create(const ha_runtime_config_t *config, ha_runtime_t **out_runtime);
HA_API ha_status_t ha_runtime_start(ha_runtime_t *runtime);
HA_API ha_status_t ha_runtime_stop(ha_runtime_t *runtime);
HA_API ha_status_t ha_runtime_get_state(const ha_runtime_t *runtime, ha_runtime_state_t *out_state);
HA_API void ha_runtime_destroy(ha_runtime_t *runtime);
#ifdef __cplusplus
}
#endif
#endif
