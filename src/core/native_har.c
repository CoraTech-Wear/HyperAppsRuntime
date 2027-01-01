#define _POSIX_C_SOURCE 200809L
#include "hyperapps/native_har.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define HAR_LINE_SIZE 512u

static int har_valid_id(const char *value, size_t maximum) {
  size_t i = 0u;
  if (value == NULL || value[0] == '\0') return 0;
  while (value[i] != '\0') {
    unsigned char c = (unsigned char)value[i];
    if (i >= maximum ||
        !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) return 0;
    ++i;
  }
  return 1;
}

static int har_valid_relative_path(const char *value) {
  size_t i;
  if (value == NULL || value[0] == '\0' || value[0] == '/' ||
      strcmp(value, ".") == 0 || strcmp(value, "..") == 0) return 0;
  for (i = 0u; value[i] != '\0'; ++i) {
    unsigned char c = (unsigned char)value[i];
    if (i >= HA_NATIVE_HAR_EXECUTABLE_MAX ||
        c < 0x21u || c > 0x7eu || c == '\\') return 0;
  }
  if (strstr(value, "/../") != NULL ||
      strncmp(value, "../", 3u) == 0 ||
      (strlen(value) >= 3u && strcmp(value + strlen(value) - 3u, "/..") == 0)) return 0;
  return 1;
}

static int har_valid_digest(const char *value) {
  size_t i;
  if (value == NULL) return 0;
  for (i = 0u; i < HA_NATIVE_HAR_DIGEST_SIZE; ++i) {
    unsigned char c = (unsigned char)value[i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
          (c >= 'A' && c <= 'F'))) return 0;
  }
  return value[HA_NATIVE_HAR_DIGEST_SIZE] == '\0';
}

static int har_parse_u16(const char *value, uint16_t *out) {
  uint32_t result = 0u;
  size_t i = 0u;
  if (value == NULL || value[0] == '\0' || out == NULL) return 0;
  if (value[0] == '0' && value[1] != '\0') return 0;
  while (value[i] != '\0') {
    if (value[i] < '0' || value[i] > '9') return 0;
    result = result * 10u + (uint32_t)(unsigned)(value[i] - '0');
    if (result > UINT16_MAX) return 0;
    ++i;
  }
  *out = (uint16_t)result;
  return 1;
}

static int har_copy_field(char *destination, size_t capacity,
                          const char *source, size_t maximum) {
  size_t length = strlen(source);
  if (length == 0u || length > maximum) return 0;
  memcpy(destination, source, length + 1u);
  (void)capacity;
  return 1;
}

static int har_remove_tree(const char *path) {
  DIR *directory;
  struct dirent *entry;
  char child[512];
  if (path == NULL || path[0] != '/') return 0;
  directory = opendir(path);
  if (directory == NULL) return 0;
  while ((entry = readdir(directory)) != NULL) {
    struct stat info;
    if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
    if (snprintf(child, sizeof(child), "%s/%s", path, entry->d_name) >=
        (int)sizeof(child)) continue;
    if (lstat(child, &info) != 0) continue;
    if (S_ISDIR(info.st_mode)) {
      if (!har_remove_tree(child)) { closedir(directory); return 0; }
    } else if (unlink(child) != 0) {
      closedir(directory);
      return 0;
    }
  }
  closedir(directory);
  return rmdir(path) == 0;
}

ha_status_t ha_native_har_manager_init(
    ha_native_har_manager_t *manager,
    ha_native_har_manifest_t *manifests,
    size_t capacity,
    const char *install_root,
    uint32_t trusted_uid) {
  size_t length;
  if (manager == NULL || manifests == NULL || capacity == 0u ||
      install_root == NULL || install_root[0] != '/') return HA_ERR_INVALID_ARGUMENT;
  length = strlen(install_root);
  if (length == 0u || length >= sizeof(manager->install_root)) return HA_ERR_INVALID_ARGUMENT;
  memset(manager, 0, sizeof(*manager));
  memset(manifests, 0, capacity * sizeof(*manifests));
  memcpy(manager->install_root, install_root, length + 1u);
  manager->manifests = manifests;
  manager->capacity = capacity;
  manager->trusted_uid = trusted_uid;
  manager->initialized = 1u;
  return HA_OK;
}

ha_status_t ha_native_har_load_manifest(
    const char *package_dir,
    ha_native_har_manifest_t *out_manifest) {
  char path[768];
  char line[HAR_LINE_SIZE];
  FILE *file;
  ha_native_har_manifest_t manifest;
  size_t permission_count = 0u;
  int saw_header = 0, saw_app = 0, saw_native = 0, saw_end = 0;
  if (package_dir == NULL || out_manifest == NULL ||
      package_dir[0] != '/') return HA_ERR_INVALID_ARGUMENT;
  if (strlen(package_dir) + sizeof("/manifest.txt") > sizeof(path))
    return HA_ERR_INVALID_ARGUMENT;
  memset(&manifest, 0, sizeof(manifest));
  snprintf(path, sizeof(path), "%s/manifest.txt", package_dir);
  file = fopen(path, "rb");
  if (file == NULL) return HA_ERR_IO;
  while (fgets(line, (int)sizeof(line), file) != NULL) {
    char *fields[8];
    size_t field_count = 0u, i = 0u, length = strlen(line);
    if (length == 0u || line[length - 1u] != '\n') {
      (void)fclose(file); return HA_ERR_INVALID_ARGUMENT;
    }
    line[length - 1u] = '\0';
    length--;
    if (length == 0u || line[0] == ' ' || line[length - 1u] == ' ') {
      (void)fclose(file); return HA_ERR_INVALID_ARGUMENT;
    }
    while (i < length) {
      char *start = line + i;
      while (i < length && line[i] != ' ') {
        unsigned char c = (unsigned char)line[i];
        if (c < 0x21u || c > 0x7eu) {
          (void)fclose(file); return HA_ERR_INVALID_ARGUMENT;
        }
        ++i;
      }
      if (field_count >= 8u) {
        (void)fclose(file); return HA_ERR_INVALID_ARGUMENT;
      }
      fields[field_count++] = start;
      if (i < length) {
        line[i++] = '\0';
        if (i < length && line[i] == ' ') {
          (void)fclose(file); return HA_ERR_INVALID_ARGUMENT;
        }
      }
    }
    if (!saw_header) {
      uint16_t version;
      if (field_count != 2u || strcmp(fields[0], "HAPKG") != 0 ||
          !har_parse_u16(fields[1], &version) ||
          version != 1u) {
        (void)fclose(file); return HA_ERR_INVALID_ARGUMENT;
      }
      saw_header = 1;
    } else if (strcmp(fields[0], "APP") == 0) {
      if (field_count != 3u || saw_app || saw_native ||
          !har_valid_id(fields[1], HA_NATIVE_HAR_APP_ID_MAX) ||
          !har_copy_field(manifest.app_id, sizeof(manifest.app_id),
                          fields[1], HA_NATIVE_HAR_APP_ID_MAX) ||
          strlen(fields[2]) == 0u ||
          strlen(fields[2]) > HA_NATIVE_HAR_VERSION_MAX) {
        (void)fclose(file); return HA_ERR_INVALID_ARGUMENT;
      }
      memcpy(manifest.version, fields[2], strlen(fields[2]) + 1u);
      saw_app = 1;
    } else if (strcmp(fields[0], "NATIVE") == 0) {
      if (field_count != 6u || !saw_app || saw_native ||
          !har_valid_id(fields[1], HA_NATIVE_HAR_COMPONENT_ID_MAX) ||
          !har_parse_u16(fields[2], &manifest.abi_major) ||
          !har_parse_u16(fields[3], &manifest.abi_minor) ||
          !har_valid_relative_path(fields[4]) ||
          !har_valid_digest(fields[5])) {
        (void)fclose(file); return HA_ERR_INVALID_ARGUMENT;
      }
      (void)har_copy_field(manifest.component_id, sizeof(manifest.component_id),
                           fields[1], HA_NATIVE_HAR_COMPONENT_ID_MAX);
      (void)har_copy_field(manifest.executable, sizeof(manifest.executable),
                           fields[4], HA_NATIVE_HAR_EXECUTABLE_MAX);
      (void)har_copy_field(manifest.digest, sizeof(manifest.digest),
                           fields[5], HA_NATIVE_HAR_DIGEST_SIZE);
      saw_native = 1;
    } else if (strcmp(fields[0], "PERMISSION") == 0) {
      if (field_count != 2u || !saw_native ||
          permission_count >= HA_NATIVE_HAR_MAX_PERMISSIONS ||
          !har_valid_id(fields[1], HA_NATIVE_HAR_PERMISSION_MAX)) {
        (void)fclose(file); return HA_ERR_INVALID_ARGUMENT;
      }
      memcpy(manifest.permissions[permission_count].name, fields[1],
             strlen(fields[1]) + 1u);
      manifest.permissions[permission_count].active = 1u;
      permission_count++;
    } else if (strcmp(fields[0], "END") == 0) {
      uint16_t declared_permissions;
      if (field_count != 2u || !saw_app || !saw_native ||
          !har_parse_u16(fields[1], &declared_permissions) ||
          declared_permissions != (uint16_t)permission_count) {
        (void)fclose(file); return HA_ERR_INVALID_ARGUMENT;
      }
      if (saw_end) {
        (void)fclose(file); return HA_ERR_INVALID_ARGUMENT;
      }
      saw_end = 1;
    } else {
      (void)fclose(file); return HA_ERR_INVALID_ARGUMENT;
    }
  }
  (void)fclose(file);
  if (!saw_header || !saw_app || !saw_native || !saw_end ||
      manifest.abi_major != 1u) return HA_ERR_INVALID_ARGUMENT;
  manifest.active = 1u;
  *out_manifest = manifest;
  return HA_OK;
}

static ha_status_t har_validate_package(
    const char *package_dir,
    uint32_t trusted_uid,
    ha_native_har_manifest_t *manifest) {
  char executable[768];
  struct stat package_info, executable_info;
  ha_status_t status;
  if (package_dir == NULL || package_dir[0] != '/' ||
      lstat(package_dir, &package_info) != 0 ||
      !S_ISDIR(package_info.st_mode) ||
      package_info.st_uid != (uid_t)trusted_uid ||
      (package_info.st_mode & 0022) != 0) return HA_ERR_PERMISSION;
  status = ha_native_har_load_manifest(package_dir, manifest);
  if (status != HA_OK) return status;
  if (strlen(package_dir) + 1u + strlen(manifest->executable) >= sizeof(executable))
    return HA_ERR_INVALID_ARGUMENT;
  (void)snprintf(executable, sizeof(executable), "%s/%s",
                 package_dir, manifest->executable);
  if (lstat(executable, &executable_info) != 0 ||
      !S_ISREG(executable_info.st_mode) ||
      executable_info.st_uid != (uid_t)trusted_uid ||
      (executable_info.st_mode & 0111) == 0 ||
      (executable_info.st_mode & 0022) != 0) return HA_ERR_PERMISSION;
  return HA_OK;
}

static ha_status_t har_find_index(
    const ha_native_har_manager_t *manager,
    const char *app_id,
    size_t *out_index) {
  size_t i;
  if (manager == NULL || manager->initialized == 0u ||
      app_id == NULL || out_index == NULL ||
      !har_valid_id(app_id, HA_NATIVE_HAR_APP_ID_MAX)) return HA_ERR_INVALID_ARGUMENT;
  for (i = 0u; i < manager->capacity; ++i) {
    if (manager->manifests[i].active != 0u &&
        strcmp(manager->manifests[i].app_id, app_id) == 0) {
      *out_index = i;
      return HA_OK;
    }
  }
  return HA_ERR_NOT_FOUND;
}

ha_status_t ha_native_har_find(
    const ha_native_har_manager_t *manager,
    const char *app_id,
    ha_native_har_manifest_t *out_manifest) {
  size_t index;
  ha_status_t status;
  if (out_manifest == NULL) return HA_ERR_INVALID_ARGUMENT;
  status = har_find_index(manager, app_id, &index);
  if (status != HA_OK) return status;
  *out_manifest = manager->manifests[index];
  return HA_OK;
}

ha_status_t ha_native_har_register_loaded(
    ha_native_har_manager_t *manager,
    const ha_native_har_manifest_t *manifest) {
  size_t i;
  size_t free_index = manager->capacity;
  ha_status_t status;
  if (manager == NULL || manager->initialized == 0u ||
      manifest == NULL) return HA_ERR_INVALID_ARGUMENT;
  status = har_find_index(manager, manifest->app_id, &i);
  if (status == HA_OK) return HA_ERR_BUSY;
  if (status != HA_ERR_NOT_FOUND) return status;
  for (i = 0u; i < manager->capacity; ++i) {
    if (manager->manifests[i].active == 0u) {
      free_index = i;
      break;
    }
  }
  if (free_index == manager->capacity) return HA_ERR_LIMIT;
  manager->manifests[free_index] = *manifest;
  manager->manifests[free_index].active = 1u;
  return HA_OK;
}

ha_status_t ha_native_har_install(
    ha_native_har_manager_t *manager,
    const char *package_dir,
    ha_native_har_manifest_t *out_manifest) {
  ha_native_har_manifest_t staged;
  char destination[768];
  size_t i, free_index = manager->capacity;
  struct stat root_info;
  ha_status_t status;
  if (manager == NULL || manager->initialized == 0u ||
      package_dir == NULL || out_manifest == NULL) return HA_ERR_INVALID_ARGUMENT;
  status = har_validate_package(package_dir, manager->trusted_uid, &staged);
  if (status != HA_OK) return status;
  status = har_find_index(manager, staged.app_id, &i);
  if (status == HA_OK) return HA_ERR_BUSY;
  if (status != HA_ERR_NOT_FOUND) return status;
  if (lstat(manager->install_root, &root_info) != 0) {
    if (mkdir(manager->install_root, 0700) != 0) return HA_ERR_IO;
    if (lstat(manager->install_root, &root_info) != 0 ||
        root_info.st_uid != (uid_t)manager->trusted_uid ||
        (root_info.st_mode & 0022) != 0) return HA_ERR_PERMISSION;
  } else if (!S_ISDIR(root_info.st_mode) ||
             root_info.st_uid != (uid_t)manager->trusted_uid ||
             (root_info.st_mode & 0022) != 0) return HA_ERR_PERMISSION;
  for (i = 0u; i < manager->capacity; ++i) {
    if (manager->manifests[i].active == 0u) { free_index = i; break; }
  }
  if (free_index == manager->capacity) return HA_ERR_LIMIT;
  if (strlen(manager->install_root) + 1u + strlen(staged.app_id) >= sizeof(destination))
    return HA_ERR_INVALID_ARGUMENT;
  (void)snprintf(destination, sizeof(destination), "%s/%s",
                 manager->install_root, staged.app_id);
  if (lstat(destination, &root_info) == 0) return HA_ERR_BUSY;
  if (rename(package_dir, destination) != 0) return HA_ERR_IO;
  memset(&manager->manifests[free_index], 0,
         sizeof(manager->manifests[free_index]));
  manager->manifests[free_index] = staged;
  manager->manifests[free_index].active = 1u;
  *out_manifest = manager->manifests[free_index];
  return HA_OK;
}

ha_status_t ha_native_har_update(
    ha_native_har_manager_t *manager,
    const char *package_dir,
    ha_native_har_manifest_t *out_manifest) {
  ha_native_har_manifest_t staged;
  char destination[768], backup[768];
  size_t index;
  struct stat info;
  ha_status_t status;
  if (manager == NULL || manager->initialized == 0u ||
      package_dir == NULL || out_manifest == NULL) return HA_ERR_INVALID_ARGUMENT;
  status = har_validate_package(package_dir, manager->trusted_uid, &staged);
  if (status != HA_OK) return status;
  status = har_find_index(manager, staged.app_id, &index);
  if (status != HA_OK) return status;
  if (strlen(manager->install_root) + 1u + strlen(staged.app_id) >= sizeof(destination))
    return HA_ERR_INVALID_ARGUMENT;
  (void)snprintf(destination, sizeof(destination), "%s/%s",
                 manager->install_root, staged.app_id);
  (void)snprintf(backup, sizeof(backup), "%s/.%s.backup",
                 manager->install_root, staged.app_id);
  if (lstat(destination, &info) != 0 || !S_ISDIR(info.st_mode)) return HA_ERR_BAD_STATE;
  if (lstat(backup, &info) == 0) return HA_ERR_BUSY;
  if (rename(destination, backup) != 0) return HA_ERR_IO;
  if (rename(package_dir, destination) != 0) {
    (void)rename(backup, destination);
    return HA_ERR_IO;
  }
  if (!har_remove_tree(backup)) {
    (void)har_remove_tree(destination);
    (void)rename(backup, destination);
    return HA_ERR_IO;
  }
  manager->manifests[index] = staged;
  manager->manifests[index].active = 1u;
  *out_manifest = staged;
  return HA_OK;
}

ha_status_t ha_native_har_uninstall(
    ha_native_har_manager_t *manager,
    const char *app_id) {
  char destination[768];
  size_t index;
  struct stat info;
  ha_status_t status;
  if (manager == NULL || app_id == NULL) return HA_ERR_INVALID_ARGUMENT;
  status = har_find_index(manager, app_id, &index);
  if (status != HA_OK) return status;
  if (strlen(manager->install_root) + 1u + strlen(app_id) >= sizeof(destination))
    return HA_ERR_INVALID_ARGUMENT;
  (void)snprintf(destination, sizeof(destination), "%s/%s",
                 manager->install_root, app_id);
  if (lstat(destination, &info) != 0 || !S_ISDIR(info.st_mode)) return HA_ERR_BAD_STATE;
  if (!har_remove_tree(destination)) return HA_ERR_IO;
  memset(&manager->manifests[index], 0, sizeof(manager->manifests[index]));
  return HA_OK;
}
