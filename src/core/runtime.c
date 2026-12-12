#include "hyperapps/runtime.h"
#include <stdlib.h>
#include <string.h>
struct ha_runtime {
  ha_allocator_t allocator;
  ha_runtime_state_t state;
};
static void *default_alloc(void *user_data, size_t size) {
  (void)user_data;
  return malloc(size);
}
static void default_free(void *user_data, void *ptr) {
  (void)user_data;
  free(ptr);
}
static int allocator_is_valid(const ha_allocator_t *a) {
  return a != NULL && a->struct_size >= sizeof(ha_allocator_t) && a->alloc != NULL && a->free != NULL;
}
ha_status_t ha_runtime_create(const ha_runtime_config_t *config, ha_runtime_t **out_runtime) {
  ha_allocator_t allocator;
  ha_runtime_t *runtime;
  if (out_runtime == NULL) return HA_ERR_INVALID_ARGUMENT;
  *out_runtime = NULL;
  if (config == NULL || config->struct_size < sizeof(ha_runtime_config_t)) return HA_ERR_INVALID_ARGUMENT;
  if (config->abi_version != HA_ABI_VERSION) return HA_ERR_ABI_MISMATCH;
  if (config->allocator == NULL) {
    allocator.struct_size = sizeof(allocator);
    allocator.user_data = NULL;
    allocator.alloc = default_alloc;
    allocator.free = default_free;
  } else {
    if (!allocator_is_valid(config->allocator)) return HA_ERR_INVALID_ARGUMENT;
    allocator = *config->allocator;
  }
  runtime = (ha_runtime_t *)allocator.alloc(allocator.user_data, sizeof(*runtime));
  if (runtime == NULL) return HA_ERR_NO_MEMORY;
  memset(runtime, 0, sizeof(*runtime));
  runtime->allocator = allocator;
  runtime->state = HA_RUNTIME_CREATED;
  *out_runtime = runtime;
  return HA_OK;
}
ha_status_t ha_runtime_start(ha_runtime_t *runtime) {
  if (runtime == NULL) return HA_ERR_INVALID_ARGUMENT;
  if (runtime->state != HA_RUNTIME_CREATED) return HA_ERR_BAD_STATE;
  runtime->state = HA_RUNTIME_RUNNING;
  return HA_OK;
}
ha_status_t ha_runtime_stop(ha_runtime_t *runtime) {
  if (runtime == NULL) return HA_ERR_INVALID_ARGUMENT;
  if (runtime->state == HA_RUNTIME_STOPPED) return HA_OK;
  if (runtime->state != HA_RUNTIME_RUNNING) return HA_ERR_BAD_STATE;
  runtime->state = HA_RUNTIME_STOPPED;
  return HA_OK;
}
ha_status_t ha_runtime_get_state(const ha_runtime_t *runtime, ha_runtime_state_t *out_state) {
  if (runtime == NULL || out_state == NULL) return HA_ERR_INVALID_ARGUMENT;
  *out_state = runtime->state;
  return HA_OK;
}
void ha_runtime_destroy(ha_runtime_t *runtime) {
  ha_allocator_t allocator;
  if (runtime == NULL) return;
  allocator = runtime->allocator;
  if (allocator.free != NULL) allocator.free(allocator.user_data, runtime);
}
