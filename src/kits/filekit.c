#include "hyperapps/filekit.h"

#include <stdio.h>
#include <string.h>

#define FILEKIT_SERVICE_ID "runtime.files"
#define FILEKIT_JSON_CAPACITY (HA_FILEKIT_PATH_MAX * 6u + 128u)

static ha_status_t filekit_validate_path(const char *path, size_t *out_length) {
  size_t length;
  size_t segment_start = 0u;
  size_t i;
  if (path == NULL || out_length == NULL) return HA_ERR_INVALID_ARGUMENT;
  length = strlen(path);
  if (length == 0u || length > HA_FILEKIT_PATH_MAX || path[0] == '/') {
    return HA_ERR_INVALID_ARGUMENT;
  }
  for (i = 0u; i <= length; ++i) {
    unsigned char ch = (unsigned char)path[i];
    if (i != length && (ch < 0x20u || ch == 0x7fu)) return HA_ERR_INVALID_ARGUMENT;
    if (i == length || ch == '/') {
      size_t segment_length = i - segment_start;
      if (segment_length == 0u ||
          (segment_length == 1u && path[segment_start] == '.') ||
          (segment_length == 2u && path[segment_start] == '.' &&
           path[segment_start + 1u] == '.')) return HA_ERR_INVALID_ARGUMENT;
      segment_start = i + 1u;
    }
  }
  *out_length = length;
  return HA_OK;
}

static ha_status_t filekit_append_json_string(char *out, size_t capacity,
                                               size_t *used, const char *value,
                                               size_t value_length) {
  size_t i;
  if (*used + 2u >= capacity) return HA_ERR_LIMIT;
  out[(*used)++] = '"';
  for (i = 0u; i < value_length; ++i) {
    unsigned char ch = (unsigned char)value[i];
    if (ch == '"' || ch == '\\') {
      if (*used + 2u >= capacity) return HA_ERR_LIMIT;
      out[(*used)++] = '\\';
      out[(*used)++] = (char)ch;
    } else {
      if (*used + 1u >= capacity) return HA_ERR_LIMIT;
      out[(*used)++] = (char)ch;
    }
  }
  if (*used + 2u > capacity) return HA_ERR_LIMIT;
  out[(*used)++] = '"';
  out[*used] = '\0';
  return HA_OK;
}

static ha_status_t filekit_request(ha_client_t *client, const char *method,
                                   char *params, size_t params_size,
                                   ha_client_response_fn callback, void *user_data,
                                   uint64_t *out_request_id) {
  return ha_client_request(client, FILEKIT_SERVICE_ID, method, params,
                           params_size, callback, user_data, out_request_id);
}

static ha_status_t filekit_path_params(const char *path, const char *suffix,
                                       char *params, size_t capacity,
                                       size_t *out_size) {
  size_t path_length;
  size_t used = 0u;
  size_t suffix_length = suffix == NULL ? 0u : strlen(suffix);
  ha_status_t status = filekit_validate_path(path, &path_length);
  if (status != HA_OK) return status;
  if (capacity < 16u) return HA_ERR_LIMIT;
  params[used++] = '{';
  (void)memcpy(params + used, "\"path\":", 7u);
  used += 7u;
  status = filekit_append_json_string(params, capacity, &used, path, path_length);
  if (status != HA_OK) return status;
  if (used + suffix_length + 2u > capacity) return HA_ERR_LIMIT;
  if (suffix_length != 0u) {
    (void)memcpy(params + used, suffix, suffix_length);
    used += suffix_length;
  }
  params[used++] = '}';
  params[used] = '\0';
  *out_size = used;
  return HA_OK;
}

ha_status_t ha_filekit_stat(ha_client_t *client, const char *path,
                            ha_client_response_fn callback, void *user_data,
                            uint64_t *out_request_id) {
  char params[FILEKIT_JSON_CAPACITY]; size_t size = 0u;
  ha_status_t status = filekit_path_params(path, NULL, params, sizeof(params), &size);
  if (status != HA_OK) return status;
  return filekit_request(client, "stat", params, size, callback, user_data, out_request_id);
}

ha_status_t ha_filekit_list(ha_client_t *client, const char *path,
                            uint32_t offset, uint32_t limit,
                            ha_client_response_fn callback, void *user_data,
                            uint64_t *out_request_id) {
  char params[FILEKIT_JSON_CAPACITY]; char suffix[96]; size_t size = 0u;
  ha_status_t status;
  if (limit == 0u || limit > HA_FILEKIT_MAX_PAGE_SIZE) return HA_ERR_INVALID_ARGUMENT;
  (void)snprintf(suffix, sizeof(suffix), ",\"offset\":%u,\"limit\":%u",
                 (unsigned int)offset, (unsigned int)limit);
  status = filekit_path_params(path, suffix, params, sizeof(params), &size);
  if (status != HA_OK) return status;
  return filekit_request(client, "list", params, size, callback, user_data, out_request_id);
}

ha_status_t ha_filekit_mkdir(ha_client_t *client, const char *path, uint32_t mode,
                             ha_client_response_fn callback, void *user_data,
                             uint64_t *out_request_id) {
  char params[FILEKIT_JSON_CAPACITY]; char suffix[48]; size_t size = 0u;
  ha_status_t status;
  if ((mode & ~0777u) != 0u) return HA_ERR_INVALID_ARGUMENT;
  (void)snprintf(suffix, sizeof(suffix), ",\"mode\":%u", (unsigned int)mode);
  status = filekit_path_params(path, suffix, params, sizeof(params), &size);
  if (status != HA_OK) return status;
  return filekit_request(client, "mkdir", params, size, callback, user_data, out_request_id);
}

ha_status_t ha_filekit_remove(ha_client_t *client, const char *path,
                              ha_client_response_fn callback, void *user_data,
                              uint64_t *out_request_id) {
  char params[FILEKIT_JSON_CAPACITY]; size_t size = 0u;
  ha_status_t status = filekit_path_params(path, NULL, params, sizeof(params), &size);
  if (status != HA_OK) return status;
  return filekit_request(client, "remove", params, size, callback, user_data, out_request_id);
}

ha_status_t ha_filekit_open(ha_client_t *client, const char *path, uint32_t flags,
                            uint32_t mode, ha_client_response_fn callback,
                            void *user_data, uint64_t *out_request_id) {
  char params[FILEKIT_JSON_CAPACITY]; char suffix[80]; size_t size = 0u;
  ha_status_t status;
  if ((flags & ~0x0fu) != 0u || (mode & ~0777u) != 0u) return HA_ERR_INVALID_ARGUMENT;
  (void)snprintf(suffix, sizeof(suffix), ",\"flags\":%u,\"mode\":%u",
                 (unsigned int)flags, (unsigned int)mode);
  status = filekit_path_params(path, suffix, params, sizeof(params), &size);
  if (status != HA_OK) return status;
  return filekit_request(client, "open", params, size, callback, user_data, out_request_id);
}

ha_status_t ha_filekit_close(ha_client_t *client, uint64_t file_handle,
                             ha_client_response_fn callback, void *user_data,
                             uint64_t *out_request_id) {
  char params[64]; int written;
  if (file_handle == 0u) return HA_ERR_INVALID_ARGUMENT;
  written = snprintf(params, sizeof(params), "{\"handle\":%llu}",
                     (unsigned long long)file_handle);
  if (written < 0 || (size_t)written >= sizeof(params)) return HA_ERR_LIMIT;
  return filekit_request(client, "close", params, (size_t)written,
                         callback, user_data, out_request_id);
}
