#define _POSIX_C_SOURCE 200809L
#include "hyperapps/runtime_storage.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int main(void) {
  char root_template[] = "/tmp/ha-storage-XXXXXX";
  char root[512];
  char data[] = "native-storage-data";
  char read_data[128];
  size_t read_size = 0u;
  ha_storage_context_t storage;
  char *parent = mkdtemp(root_template);
  assert(parent != NULL);
  (void)snprintf(root, sizeof(root), "%s/storage", parent);
  assert(ha_storage_init(&storage, root, (uint32_t)geteuid()) == HA_OK);
  assert(ha_storage_write(&storage, "demo.app", HA_STORAGE_PRIVATE,
                          "settings.bin", data, strlen(data)) == HA_OK);
  assert(ha_storage_read(&storage, "demo.app", HA_STORAGE_PRIVATE,
                         "settings.bin", read_data, sizeof(read_data),
                         &read_size) == HA_OK);
  assert(read_size == strlen(data));
  assert(memcmp(read_data, data, read_size) == 0);
  assert(ha_storage_remove(&storage, "demo.app", HA_STORAGE_PRIVATE,
                           "settings.bin") == HA_OK);
  assert(ha_storage_read(&storage, "demo.app", HA_STORAGE_PRIVATE,
                         "settings.bin", read_data, sizeof(read_data),
                         &read_size) == HA_ERR_NOT_FOUND);
  assert(ha_storage_write(&storage, "../bad", HA_STORAGE_PRIVATE,
                          "settings.bin", data, strlen(data)) == HA_ERR_INVALID_ARGUMENT);
  assert(ha_storage_write(&storage, "demo.app", HA_STORAGE_PRIVATE,
                          "../bad", data, strlen(data)) == HA_ERR_INVALID_ARGUMENT);
  (void)rmdir(root);
  (void)rmdir(parent);
  puts("Runtime storage tests passed");
  return 0;
}
