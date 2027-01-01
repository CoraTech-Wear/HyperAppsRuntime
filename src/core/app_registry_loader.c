#define _GNU_SOURCE
#include "hyperapps/app_registry_loader.h"

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

static int id_valid(const char *value, size_t max_length) {
  size_t i = 0u;
  if (value == NULL || value[0] == '\0') return 0;
  while (value[i] != '\0') {
    unsigned char ch = (unsigned char)value[i];
    if (i >= max_length ||
        !((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
          (ch >= '0' && ch <= '9') || ch == '_' || ch == '-' || ch == '.'))
      return 0;
    i++;
  }
  return 1;
}

static int digest_valid(const char *value) {
  size_t i;
  /* Check token length before indexing: callers may provide scratch storage
   * sized to the exact file length, so a short final token must not cause
   * reads into bytes beyond the file buffer. */
  if (value == NULL || strlen(value) != HA_APP_REGISTRY_DIGEST_HEX_SIZE)
    return 0;
  for (i = 0u; i < HA_APP_REGISTRY_DIGEST_HEX_SIZE; ++i) {
    unsigned char ch = (unsigned char)value[i];
    if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') ||
          (ch >= 'A' && ch <= 'F'))) return 0;
  }
  return value[HA_APP_REGISTRY_DIGEST_HEX_SIZE] == '\0';
}

static int file_name_valid(const char *name) {
  size_t i = 0u;
  if (name == NULL || name[0] == '\0') return 0;
  if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return 0;
  while (name[i] != '\0') {
    unsigned char ch = (unsigned char)name[i];
    if (i >= HA_APP_REGISTRY_FILE_NAME_MAX ||
        !((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
          (ch >= '0' && ch <= '9') || ch == '_' || ch == '-' || ch == '.'))
      return 0;
    i++;
  }
  return 1;
}

static int parse_u32(const char *value, uint32_t *out) {
  uint64_t result = 0u;
  size_t i = 0u;
  if (value == NULL || value[0] == '\0' || out == NULL) return 0;
  if (value[0] == '0' && value[1] != '\0') return 0;
  while (value[i] != '\0') {
    if (value[i] < '0' || value[i] > '9') return 0;
    result = result * 10u + (uint64_t)(unsigned)(value[i] - '0');
    if (result > UINT32_MAX) return 0;
    i++;
  }
  *out = (uint32_t)result;
  return 1;
}

static int split_fields(char *line, size_t length, char *fields[],
                        size_t max_fields, size_t *out_count) {
  size_t i = 0u, count = 0u;
  if (length == 0u || line[0] == ' ' || line[length - 1u] == ' ') return 0;
  while (i < length) {
    size_t start = i;
    while (i < length && line[i] != ' ') {
      unsigned char ch = (unsigned char)line[i];
      if (ch < 0x21u || ch > 0x7eu) return 0;
      i++;
    }
    if (i == start || count >= max_fields) return 0;
    fields[count++] = line + start;
    if (i < length) {
      line[i] = '\0';
      i++;
      if (i < length && line[i] == ' ') return 0;
      if (i == length) return 0;
    }
  }
  *out_count = count;
  return 1;
}

static ha_status_t parse_registry(uint8_t *buffer, size_t size,
                                  ha_app_registry_t *registry,
                                  ha_app_record_t *records,
                                  size_t record_capacity,
                                  ha_app_component_t *components,
                                  size_t component_capacity,
                                  size_t *out_app_count,
                                  size_t *out_component_count) {
  ha_app_registry_t staging;
  size_t pos = 0u;
  uint32_t app_count = 0u, component_count = 0u;
  int saw_header = 0, saw_end = 0;
  ha_status_t status = ha_app_registry_init(&staging, records, record_capacity);
  if (status != HA_OK) return status;

  while (pos < size) {
    const uint8_t *newline = memchr(buffer + pos, '\n', size - pos);
    size_t line_length;
    size_t next_pos;
    char *line;
    char *fields[8];
    size_t field_count = 0u;
    if (newline == NULL) return HA_ERR_INVALID_ARGUMENT;
    line_length = (size_t)(newline - (buffer + pos));
    if (line_length == 0u || line_length > HA_APP_REGISTRY_MAX_LINE_SIZE)
      return HA_ERR_INVALID_ARGUMENT;
    next_pos = pos + line_length + 1u;
    line = (char *)(buffer + pos);
    line[line_length] = '\0';

    if (!split_fields(line, line_length, fields, 8u, &field_count))
      return HA_ERR_INVALID_ARGUMENT;

    if (!saw_header) {
      uint32_t version;
      if (field_count != 2u || strcmp(fields[0], "HAREG") != 0)
        return HA_ERR_INVALID_ARGUMENT;
      if (!parse_u32(fields[1], &version)) return HA_ERR_INVALID_ARGUMENT;
      if (version != HA_APP_REGISTRY_FORMAT_VERSION)
        return HA_ERR_NOT_SUPPORTED;
      saw_header = 1;
      pos = next_pos;
      continue;
    }

    if (strcmp(fields[0], "APP") == 0) {
      uint32_t uid, gid, enabled;
      ha_app_record_t record;
      if (field_count != 7u) return HA_ERR_INVALID_ARGUMENT;
      if (!id_valid(fields[1], HA_APP_REGISTRY_ID_MAX) ||
          !parse_u32(fields[2], &uid) || !parse_u32(fields[3], &gid) ||
          !parse_u32(fields[4], &enabled) || enabled > 1u ||
          !digest_valid(fields[5]) || !digest_valid(fields[6]))
        return HA_ERR_INVALID_ARGUMENT;
      memset(&record, 0, sizeof(record));
      memcpy(record.app_id, fields[1], strlen(fields[1]) + 1u);
      memcpy(record.package_digest, fields[5], strlen(fields[5]) + 1u);
      memcpy(record.manifest_digest, fields[6], strlen(fields[6]) + 1u);
      record.uid = uid;
      record.gid = gid;
      record.enabled = (uint8_t)enabled;
      status = ha_app_registry_register(&staging, &record);
      if (status != HA_OK) return status;
      app_count++;
    } else if (strcmp(fields[0], "COMPONENT") == 0) {
      ha_app_record_t owner;
      size_t i;
      if (field_count != 3u) return HA_ERR_INVALID_ARGUMENT;
      if (!id_valid(fields[1], HA_APP_REGISTRY_ID_MAX) ||
          !id_valid(fields[2], HA_APP_COMPONENT_ID_MAX))
        return HA_ERR_INVALID_ARGUMENT;
      if (ha_app_registry_find(&staging, fields[1], &owner) != HA_OK)
        return HA_ERR_INVALID_ARGUMENT;
      for (i = 0u; i < (size_t)component_count; ++i) {
        if (strcmp(components[i].app_id, fields[1]) == 0 &&
            strcmp(components[i].component_id, fields[2]) == 0)
          return HA_ERR_BUSY;
      }
      if ((size_t)component_count >= component_capacity) return HA_ERR_LIMIT;
      memcpy(components[component_count].app_id, fields[1],
             strlen(fields[1]) + 1u);
      memcpy(components[component_count].component_id, fields[2],
             strlen(fields[2]) + 1u);
      component_count++;
    } else if (strcmp(fields[0], "END") == 0) {
      uint32_t expected_apps, expected_components;
      if (field_count != 3u) return HA_ERR_INVALID_ARGUMENT;
      if (!parse_u32(fields[1], &expected_apps) ||
          !parse_u32(fields[2], &expected_components))
        return HA_ERR_INVALID_ARGUMENT;
      if (expected_apps != app_count ||
          expected_components != component_count)
        return HA_ERR_INVALID_ARGUMENT;
      if (next_pos != size) return HA_ERR_INVALID_ARGUMENT;
      saw_end = 1;
      pos = next_pos;
      break;
    } else {
      return HA_ERR_INVALID_ARGUMENT;
    }
    pos = next_pos;
  }

  if (!saw_header || !saw_end) return HA_ERR_INVALID_ARGUMENT;
  *registry = staging;
  *out_app_count = (size_t)app_count;
  *out_component_count = (size_t)component_count;
  return HA_OK;
}

static void zero_outputs(ha_app_registry_t *registry, ha_app_record_t *records,
                         size_t record_capacity,
                         ha_app_component_t *components,
                         size_t component_capacity, size_t *out_app_count,
                         size_t *out_component_count) {
  memset(registry, 0, sizeof(*registry));
  memset(records, 0, record_capacity * sizeof(*records));
  memset(components, 0, component_capacity * sizeof(*components));
  *out_app_count = 0u;
  *out_component_count = 0u;
}

ha_status_t ha_app_registry_load_file(
    const char *root_dir, const char *file_name, uint32_t trusted_uid,
    ha_app_registry_t *registry, ha_app_record_t *records,
    size_t record_capacity, ha_app_component_t *components,
    size_t component_capacity, size_t *out_app_count,
    size_t *out_component_count, uint8_t *scratch, size_t scratch_capacity) {
  struct stat directory_info, file_info;
  int dir_fd = -1, file_fd = -1;
  size_t total = 0u, file_size;
  ha_status_t status;

  if (root_dir == NULL || file_name == NULL || registry == NULL ||
      records == NULL || components == NULL || out_app_count == NULL ||
      out_component_count == NULL || scratch == NULL ||
      record_capacity == 0u ||
      record_capacity > HA_APP_REGISTRY_MAX_RECORDS ||
      component_capacity == 0u ||
      component_capacity > HA_APP_REGISTRY_MAX_COMPONENTS ||
      scratch_capacity == 0u)
    return HA_ERR_INVALID_ARGUMENT;

  zero_outputs(registry, records, record_capacity, components,
               component_capacity, out_app_count, out_component_count);

  if (root_dir[0] != '/' || !file_name_valid(file_name))
    return HA_ERR_INVALID_ARGUMENT;

  dir_fd = open(root_dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
  if (dir_fd < 0) return errno == ELOOP ? HA_ERR_PERMISSION : HA_ERR_IO;
  status = HA_OK;
  if (fstat(dir_fd, &directory_info) != 0 ||
      !S_ISDIR(directory_info.st_mode))
    status = HA_ERR_IO;
  else if (directory_info.st_uid != (uid_t)trusted_uid ||
           (directory_info.st_mode & 0022) != 0)
    status = HA_ERR_PERMISSION;
  if (status != HA_OK) {
    (void)close(dir_fd);
    return status;
  }

  file_fd = openat(dir_fd, file_name, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
  if (file_fd < 0) {
    status = errno == ELOOP ? HA_ERR_PERMISSION : HA_ERR_IO;
    (void)close(dir_fd);
    return status;
  }
  if (fstat(file_fd, &file_info) != 0 || !S_ISREG(file_info.st_mode)) {
    (void)close(file_fd);
    (void)close(dir_fd);
    return HA_ERR_INVALID_ARGUMENT;
  }
  if (file_info.st_uid != (uid_t)trusted_uid ||
      (file_info.st_mode & 0022) != 0) {
    (void)close(file_fd);
    (void)close(dir_fd);
    return HA_ERR_PERMISSION;
  }
  if (file_info.st_size <= 0) {
    (void)close(file_fd);
    (void)close(dir_fd);
    return HA_ERR_INVALID_ARGUMENT;
  }
  if ((uint64_t)file_info.st_size > HA_APP_REGISTRY_MAX_FILE_SIZE ||
      (uint64_t)file_info.st_size > (uint64_t)scratch_capacity) {
    (void)close(file_fd);
    (void)close(dir_fd);
    return HA_ERR_LIMIT;
  }
  file_size = (size_t)file_info.st_size;

  while (total < file_size) {
    ssize_t count = read(file_fd, scratch + total, file_size - total);
    if (count > 0) {
      total += (size_t)count;
      continue;
    }
    if (count < 0 && errno == EINTR) continue;
    (void)close(file_fd);
    (void)close(dir_fd);
    return count == 0 ? HA_ERR_BAD_STATE : HA_ERR_IO;
  }
  {
    uint8_t extra;
    ssize_t count;
    do {
      count = read(file_fd, &extra, 1u);
    } while (count < 0 && errno == EINTR);
    if (count != 0) {
      (void)close(file_fd);
      (void)close(dir_fd);
      return HA_ERR_BAD_STATE;
    }
  }
  (void)close(file_fd);
  (void)close(dir_fd);

  status = parse_registry(scratch, file_size, registry, records,
                          record_capacity, components, component_capacity,
                          out_app_count, out_component_count);
  if (status != HA_OK)
    zero_outputs(registry, records, record_capacity, components,
                 component_capacity, out_app_count, out_component_count);
  return status;
}
