#define _POSIX_C_SOURCE 200809L
#include "hyperapps/native_har.h"

#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void write_file(const char *path, const char *content) {
  FILE *file = fopen(path, "wb");
  assert(file != NULL);
  assert(fwrite(content, 1u, strlen(content), file) == strlen(content));
  assert(fclose(file) == 0);
}

static void make_package(const char *path, const char *version) {
  char manifest[512];
  char executable[512];
  assert(mkdir(path, 0700) == 0);
  (void)snprintf(manifest, sizeof(manifest),
      "HAPKG 1\n"
      "APP demo.app %s\n"
      "NATIVE demo.component 1 0 bin/demo "
      "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\n"
      "PERMISSION storage.private\n"
      "PERMISSION logging.write\n"
      "END 2\n",
      version);
  (void)snprintf(executable, sizeof(executable), "%s/bin", path);
  assert(mkdir(executable, 0700) == 0);
  (void)snprintf(executable, sizeof(executable), "%s/manifest.txt", path);
  write_file(executable, manifest);
  (void)snprintf(executable, sizeof(executable), "%s/bin/demo", path);
  write_file(executable, "#!/bin/sh\nexit 0\n");
  assert(chmod(executable, 0700) == 0);
}

int main(void) {
  char staging_template[] = "/tmp/ha-native-har-stage-XXXXXX";
  char staging[512];
  char root_template[] = "/tmp/ha-native-har-root-XXXXXX";
  char root[512];
  char updated_template[] = "/tmp/ha-native-har-update-XXXXXX";
  char updated[512];
  ha_native_har_manager_t manager;
  ha_native_har_manifest_t manifests[4];
  ha_native_har_manifest_t manifest;
  char *stage_parent;
  char *root_parent;
  char *update_parent;

  stage_parent = mkdtemp(staging_template);
  assert(stage_parent != NULL);
  (void)snprintf(staging, sizeof(staging), "%s/demo", stage_parent);
  make_package(staging, "1.0.0");
  root_parent = mkdtemp(root_template);
  assert(root_parent != NULL);
  (void)snprintf(root, sizeof(root), "%s/installed", root_parent);
  assert(ha_native_har_manager_init(&manager, manifests, 4u,
                                    root, (uint32_t)geteuid()) == HA_OK);
  assert(ha_native_har_load_manifest(staging, &manifest) == HA_OK);
  assert(strcmp(manifest.app_id, "demo.app") == 0);
  assert(manifest.permissions[0].active != 0u);
  assert(manifest.permissions[1].active != 0u);
  assert(ha_native_har_install(&manager, staging, &manifest) == HA_OK);
  char duplicate[512];
  (void)snprintf(duplicate, sizeof(duplicate), "%s/duplicate", stage_parent);
  make_package(duplicate, "1.0.0");
  assert(ha_native_har_install(&manager, duplicate, &manifest) == HA_ERR_BUSY);
  assert(ha_native_har_find(&manager, "demo.app", &manifest) == HA_OK);

  update_parent = mkdtemp(updated_template);
  assert(update_parent != NULL);
  (void)snprintf(updated, sizeof(updated), "%s/demo", update_parent);
  make_package(updated, "1.1.0");
  assert(ha_native_har_update(&manager, updated, &manifest) == HA_OK);
  assert(strcmp(manifest.version, "1.1.0") == 0);
  assert(ha_native_har_find(&manager, "demo.app", &manifest) == HA_OK);
  assert(strcmp(manifest.version, "1.1.0") == 0);
  assert(ha_native_har_register_loaded(&manager, &manifest) == HA_ERR_BUSY);
  assert(ha_native_har_uninstall(&manager, "demo.app") == HA_OK);
  assert(ha_native_har_find(&manager, "demo.app", &manifest) == HA_ERR_NOT_FOUND);

  (void)rmdir(stage_parent);
  (void)rmdir(update_parent);
  (void)rmdir(root_parent);
  puts("Native HAR manifest and transaction tests passed");
  return 0;
}
