#include "hyperapps/runtime.h"
#include <assert.h>
#include <stddef.h>
#include <stdlib.h>
static size_t allocation_count;
static void *counting_alloc(void *user_data, size_t size) {
  (void)user_data;
  allocation_count++;
  return malloc(size);
}
static void counting_free(void *user_data, void *ptr) {
  (void)user_data;
  free(ptr);
}
int main(void) {
  ha_runtime_config_t config = HA_RUNTIME_CONFIG_INIT;
  ha_runtime_t *runtime = NULL;
  ha_runtime_state_t state = HA_RUNTIME_STOPPED;
  ha_allocator_t allocator = { sizeof(ha_allocator_t), NULL, counting_alloc, counting_free };
  assert(ha_runtime_create(NULL, &runtime) == HA_ERR_INVALID_ARGUMENT);
  assert(runtime == NULL);
  config.abi_version++;
  assert(ha_runtime_create(&config, &runtime) == HA_ERR_ABI_MISMATCH);
  assert(runtime == NULL);
  config.abi_version = HA_ABI_VERSION;
  config.allocator = &allocator;
  assert(ha_runtime_create(&config, &runtime) == HA_OK);
  assert(runtime != NULL && allocation_count == 1u);
  assert(ha_runtime_get_state(runtime, &state) == HA_OK && state == HA_RUNTIME_CREATED);
  assert(ha_runtime_start(runtime) == HA_OK);
  assert(ha_runtime_start(runtime) == HA_ERR_BAD_STATE);
  assert(ha_runtime_get_state(runtime, &state) == HA_OK && state == HA_RUNTIME_RUNNING);
  assert(ha_runtime_stop(runtime) == HA_OK);
  assert(ha_runtime_stop(runtime) == HA_OK);
  assert(ha_runtime_get_state(runtime, &state) == HA_OK && state == HA_RUNTIME_STOPPED);
  ha_runtime_destroy(runtime);
  ha_runtime_destroy(NULL);
  return 0;
}
