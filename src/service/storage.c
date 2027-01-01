#define _POSIX_C_SOURCE 200809L
#include "hyperapps/runtime_storage.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int storage_valid_id(const char *value) {
  size_t i = 0u;
  if (value == NULL || value[0] == '\0') return 0;
  while (value[i] != '\0') {
    unsigned char c = (unsigned char)value[i];
    if (i >= 63u ||
        !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) return 0;
    ++i;
  }
  return 1;
}

static int storage_valid_name(const char *value) {
  size_t i;
  if (value == NULL || value[0] == '\0' || value[0] == '/' ||
      strcmp(value, ".") == 0 || strcmp(value, "..") == 0) return 0;
  for (i = 0u; value[i] != '\0'; ++i) {
    if (i >= 255u || value[i] == '\\') return 0;
  }
  if (strstr(value, "/../") != NULL ||
      strncmp(value, "../", 3u) == 0 ||
      (strlen(value) >= 3u && strcmp(value + strlen(value) - 3u, "/..") == 0)) return 0;
  return 1;
}

static const char *storage_scope_name(ha_storage_scope_t scope) {
  switch (scope) {
    case HA_STORAGE_PRIVATE: return "private";
    case HA_STORAGE_SHARED: return "shared";
    case HA_STORAGE_TEMP: return "tmp";
    case HA_STORAGE_CONFIG: return "config";
    case HA_STORAGE_PERSISTENT: return "persistent";
    default: return NULL;
  }
}

static ha_status_t storage_make_dir(const char *path, uint32_t trusted_uid) {
  struct stat info;
  if (mkdir(path, 0700) == 0) return HA_OK;
  if (errno != EEXIST) return HA_ERR_IO;
  if (lstat(path, &info) != 0 || !S_ISDIR(info.st_mode) ||
      info.st_uid != (uid_t)trusted_uid || (info.st_mode & 0022) != 0)
    return HA_ERR_PERMISSION;
  return HA_OK;
}

static ha_status_t storage_build_path(
    ha_storage_context_t *context,
    const char *app_id,
    ha_storage_scope_t scope,
    const char *relative_name,
    char *out_path,
    size_t capacity) {
  const char *scope_name = storage_scope_name(scope);
  int written;
  if (scope_name == NULL || !storage_valid_id(app_id) ||
      !storage_valid_name(relative_name)) return HA_ERR_INVALID_ARGUMENT;
  written = snprintf(out_path, capacity, "%s/%s/%s/%s",
                     context->root_dir, scope_name, app_id, relative_name);
  if (written < 0 || (size_t)written >= capacity) return HA_ERR_INVALID_ARGUMENT;
  return HA_OK;
}

ha_status_t ha_storage_init(ha_storage_context_t *context,
                            const char *root_dir,
                            uint32_t trusted_uid) {
  size_t length;
  struct stat info;
  if (context == NULL || root_dir == NULL || root_dir[0] != '/') return HA_ERR_INVALID_ARGUMENT;
  length = strlen(root_dir);
  if (length == 0u || length >= sizeof(context->root_dir)) return HA_ERR_INVALID_ARGUMENT;
  memset(context, 0, sizeof(*context));
  if (mkdir(root_dir, 0700) != 0 && errno != EEXIST) return HA_ERR_IO;
  if (lstat(root_dir, &info) != 0 || !S_ISDIR(info.st_mode) ||
      info.st_uid != (uid_t)trusted_uid || (info.st_mode & 0022) != 0)
    return HA_ERR_PERMISSION;
  memcpy(context->root_dir, root_dir, length + 1u);
  context->trusted_uid = trusted_uid;
  context->initialized = 1u;
  return HA_OK;
}

static ha_status_t storage_prepare_app_dir(
    ha_storage_context_t *context,
    const char *app_id,
    ha_storage_scope_t scope) {
  char scope_path[512], app_path[768];
  const char *scope_name = storage_scope_name(scope);
  int written;
  if (!context->initialized || scope_name == NULL ||
      !storage_valid_id(app_id)) return HA_ERR_INVALID_ARGUMENT;
  written = snprintf(scope_path, sizeof(scope_path), "%s/%s",
                     context->root_dir, scope_name);
  if (written < 0 || (size_t)written >= (int)sizeof(scope_path)) return HA_ERR_INVALID_ARGUMENT;
  if (storage_make_dir(scope_path, context->trusted_uid) != HA_OK) return HA_ERR_PERMISSION;
  written = snprintf(app_path, sizeof(app_path), "%s/%s",
                     scope_path, app_id);
  if (written < 0 || (size_t)written >= (int)sizeof(app_path)) return HA_ERR_INVALID_ARGUMENT;
  return storage_make_dir(app_path, context->trusted_uid);
}

ha_status_t ha_storage_write(ha_storage_context_t *context,
                             const char *app_id,
                             ha_storage_scope_t scope,
                             const char *relative_name,
                             const void *data,
                             size_t size) {
  char path[768];
  int fd;
  size_t written_total = 0u;
  ha_status_t status;
  if (context == NULL || context->initialized == 0u ||
      data == NULL || size == 0u) return HA_ERR_INVALID_ARGUMENT;
  status = storage_prepare_app_dir(context, app_id, scope);
  if (status != HA_OK) return status;
  status = storage_build_path(context, app_id, scope, relative_name, path, sizeof(path));
  if (status != HA_OK) return status;
  fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
  if (fd < 0) return errno == ELOOP ? HA_ERR_PERMISSION : HA_ERR_IO;
  while (written_total < size) {
    ssize_t count = write(fd, (const unsigned char *)data + written_total,
                          size - written_total);
    if (count > 0) { written_total += (size_t)count; continue; }
    if (count < 0 && errno == EINTR) continue;
    (void)close(fd);
    (void)unlink(path);
    return HA_ERR_IO;
  }
  if (close(fd) != 0) return HA_ERR_IO;
  return HA_OK;
}

ha_status_t ha_storage_read(ha_storage_context_t *context,
                            const char *app_id,
                            ha_storage_scope_t scope,
                            const char *relative_name,
                            void *data,
                            size_t capacity,
                            size_t *out_size) {
  char path[768];
  int fd;
  size_t total = 0u;
  ha_status_t status;
  if (context == NULL || context->initialized == 0u ||
      data == NULL || out_size == NULL || capacity == 0u) return HA_ERR_INVALID_ARGUMENT;
  *out_size = 0u;
  status = storage_build_path(context, app_id, scope, relative_name, path, sizeof(path));
  if (status != HA_OK) return status;
  fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
  if (fd < 0) return errno == ENOENT ? HA_ERR_NOT_FOUND :
         errno == ELOOP ? HA_ERR_PERMISSION : HA_ERR_IO;
  while (total < capacity) {
    ssize_t count = read(fd, (unsigned char *)data + total, capacity - total);
    if (count > 0) { total += (size_t)count; continue; }
    if (count < 0 && errno == EINTR) continue;
    break;
  }
  (void)close(fd);
  *out_size = total;
  return HA_OK;
}

ha_status_t ha_storage_remove(ha_storage_context_t *context,
                              const char *app_id,
                              ha_storage_scope_t scope,
                              const char *relative_name) {
  char path[768];
  ha_status_t status;
  if (context == NULL) return HA_ERR_INVALID_ARGUMENT;
  status = storage_build_path(context, app_id, scope, relative_name, path, sizeof(path));
  if (status != HA_OK) return status;
  if (unlink(path) == 0) return HA_OK;
  return errno == ENOENT ? HA_ERR_NOT_FOUND : HA_ERR_IO;
}
