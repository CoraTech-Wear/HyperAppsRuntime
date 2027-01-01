#define _POSIX_C_SOURCE 200809L
#include "hyperapps/runtime.h"
#include "hyperapps/service.h"
#include "hyperapps/router.h"
#include "hyperapps/service_policy.h"
#include "hyperapps/haip_connection_manager.h"
#include "hyperapps/secure_random.h"
#include "hyperapps/app_registry.h"
#include "hyperapps/app_registry_loader.h"
#include "hyperapps/launch_registry.h"
#include "hyperapps/process_supervisor.h"
#include "hyperapps/launch_broker_linux.h"
#include "hyperapps/broker_control.h"
#include "hyperapps/native_har.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <poll.h>
#include <time.h>
#include <unistd.h>
#include <dirent.h>

#define DAEMON_MAX_CLIENTS 4u
#define DAEMON_FRAME_CAPACITY (64u * 1024u)
#define DAEMON_MAX_FRAME_SIZE (60u * 1024u)
#define DAEMON_PATH_CAPACITY 512u
#define DAEMON_PERMISSION_CAPACITY 64u
#define DAEMON_APP_REGISTRY_CAPACITY 64u
#define DAEMON_APP_COMPONENT_CAPACITY 128u
#define DAEMON_REGISTRY_SCRATCH_SIZE HA_APP_REGISTRY_MAX_FILE_SIZE
#define DAEMON_LAUNCH_CAPACITY 16u
#define DAEMON_PROCESS_CAPACITY 16u
#define DAEMON_NATIVE_HAR_CAPACITY 32u

typedef struct daemon_process_context {
  ha_launch_registry_t *launch_registry;
  ha_process_supervisor_t *process_supervisor;
} daemon_process_context_t;

static volatile sig_atomic_t g_stop_requested = 0;
static haip_connection_slot_t g_slots[DAEMON_MAX_CLIENTS];
static uint8_t g_rx_buffers[DAEMON_MAX_CLIENTS][DAEMON_FRAME_CAPACITY];
static char g_tx_buffers[DAEMON_MAX_CLIENTS][DAEMON_FRAME_CAPACITY];
static char g_response_buffers[DAEMON_MAX_CLIENTS][DAEMON_MAX_FRAME_SIZE];
static char g_error_buffers[DAEMON_MAX_CLIENTS][64u];
static ha_launch_entry_t g_launch_entries[DAEMON_LAUNCH_CAPACITY];
static ha_launch_registry_t g_launch_registry;
static ha_process_slot_t g_process_slots[DAEMON_PROCESS_CAPACITY];
static ha_process_supervisor_t g_process_supervisor;
static daemon_process_context_t g_process_context;
static ha_native_har_manager_t g_native_har_manager;
static ha_native_har_manifest_t g_native_har_manifests[DAEMON_NATIVE_HAR_CAPACITY];
static int g_broker_listener_fd = -1;
static int g_broker_control_fd = -1;
static uint64_t g_broker_epoch = 0u;

typedef struct daemon_service_context {
  ha_service_router_t *router;
  const ha_app_registry_t *app_registry;
  ha_launch_registry_t *launch_registry;
  ha_process_supervisor_t *process_supervisor;
  ha_native_har_manager_t *native_har_manager;
} daemon_service_context_t;

typedef struct daemon_options {
  char runtime_root[DAEMON_PATH_CAPACITY];
  char socket_path[DAEMON_PATH_CAPACITY];
  char registry_root[DAEMON_PATH_CAPACITY];
  char registry_file[HA_APP_REGISTRY_FILE_NAME_MAX + 1u];
  char native_har_root[DAEMON_PATH_CAPACITY];
  char broker_name[101u];
  uint32_t registry_trusted_uid;
  uid_t broker_uid;
  gid_t broker_gid;
  uint8_t registry_configured;
  uint8_t registry_uid_configured;
  uint8_t broker_configured;
} daemon_options_t;

static uint64_t monotonic_time_ms(void) {
  struct timespec value;
  if (clock_gettime(CLOCK_MONOTONIC, &value) != 0 || value.tv_sec < 0) return 0u;
  return (uint64_t)value.tv_sec * UINT64_C(1000) +
         (uint64_t)value.tv_nsec / UINT64_C(1000000);
}

static void on_process_exit(pid_t pid, void *context) {
  daemon_process_context_t *process_context =
      (daemon_process_context_t *)context;
  if (process_context != NULL &&
      process_context->launch_registry != NULL) {
    (void)ha_launch_registry_revoke_pid(
        process_context->launch_registry, (uint32_t)pid);
  }
  if (process_context != NULL &&
      process_context->process_supervisor != NULL) {
    size_t i;
    for (i = 0u; i < process_context->process_supervisor->capacity; ++i) {
      ha_process_slot_t *slot =
          &process_context->process_supervisor->slots[i];
      if (slot->state == HA_PROCESS_EXITED) {
        ha_process_ref_t ref;
        ref.slot_index = (uint32_t)i;
        ref.generation = slot->generation;
        (void)ha_process_release(process_context->process_supervisor, ref);
      }
    }
  }
  (void)fprintf(stderr, "runtime: child exited pid=%ld\n", (long)pid);
}

static void on_haip_close(void *context,
                          haip_connection_manager_t *manager,
                          size_t slot_index,
                          haip_connection_close_reason_t reason) {
  daemon_service_context_t *service_context =
      (daemon_service_context_t *)context;
  (void)manager;
  if (service_context != NULL && service_context->launch_registry != NULL) {
    (void)ha_launch_registry_unbind_slot(
        service_context->launch_registry, (uint32_t)slot_index);
  }
  (void)fprintf(stderr, "runtime: HAIP slot closed index=%zu reason=%d\n",
                slot_index, (int)reason);
}

static void broker_close_control_epoch(ha_launch_registry_t *launch_registry) {
  if (g_broker_control_fd >= 0) {
    (void)close(g_broker_control_fd);
    g_broker_control_fd = -1;
  }
  if (launch_registry != NULL && g_broker_epoch != 0u) {
    (void)ha_launch_registry_revoke_epoch(launch_registry, g_broker_epoch);
  }
  g_broker_epoch = 0u;
}

static ha_status_t daemon_register_native_hars(
    ha_native_har_manager_t *manager) {
  DIR *directory;
  struct dirent *entry;
  size_t count = 0u;
  if (manager == NULL || manager->initialized == 0u)
    return HA_ERR_INVALID_ARGUMENT;
  directory = opendir(manager->install_root);
  if (directory == NULL) {
    if (errno == ENOENT) return HA_OK;
    return HA_ERR_IO;
  }
  while ((entry = readdir(directory)) != NULL) {
    char package_dir[768];
    ha_native_har_manifest_t manifest;
    struct stat info;
    ha_status_t status;
    int written;
    if (strcmp(entry->d_name, ".") == 0 ||
        strcmp(entry->d_name, "..") == 0) continue;
    written = snprintf(package_dir, sizeof(package_dir),
                       "%s/%s", manager->install_root, entry->d_name);
    if (written < 0 || (size_t)written >= sizeof(package_dir)) continue;
    if (lstat(package_dir, &info) != 0 ||
        !S_ISDIR(info.st_mode)) continue;
    status = ha_native_har_load_manifest(package_dir, &manifest);
    if (status != HA_OK) continue;
    status = ha_native_har_register_loaded(manager, &manifest);
    if (status == HA_OK) ++count;
  }
  (void)closedir(directory);
  (void)fprintf(stderr,
      "runtime: loaded_native_hars=%zu\n", count);
  return HA_OK;
}

static ha_status_t broker_accept_registration(
    const daemon_options_t *options,
    ha_launch_registry_t *launch_registry,
    ha_app_registry_t *app_registry,
    haip_connection_manager_t *connections) {
  ha_broker_registration_t registration;
  int channel_fd = -1;
  const char *trusted_app_id = NULL;
  size_t slot_index = SIZE_MAX;
  ha_status_t status;
  ha_app_record_t app_record;

  if (g_broker_control_fd < 0 || g_broker_epoch == 0u ||
      options == NULL || launch_registry == NULL ||
      app_registry == NULL || connections == NULL)
    return HA_ERR_BAD_STATE;

  status = ha_broker_linux_receive_registration(
      g_broker_control_fd,
      (uid_t)options->broker_uid,
      (gid_t)options->broker_gid,
      (uid_t)geteuid(),
      &registration,
      &channel_fd);
  if (status != HA_OK) return status;

  status = ha_app_registry_find(app_registry, registration.app_id, &app_record);
  if (status != HA_OK || app_record.enabled == 0u ||
      app_record.registered == 0u) {
    (void)close(channel_fd);
    return HA_ERR_PERMISSION;
  }

  status = ha_launch_registry_begin_match(
      launch_registry, &registration, g_broker_epoch, &trusted_app_id);
  if (status != HA_OK) {
    (void)close(channel_fd);
    return status;
  }

  status = haip_connection_manager_adopt_broker_channel(
      connections, channel_fd, trusted_app_id, &slot_index);
  if (status != HA_OK) {
    (void)close(channel_fd);
    (void)ha_launch_registry_abort_match(
        launch_registry, &registration, g_broker_epoch);
    return status;
  }

  status = ha_launch_registry_commit_match(
      launch_registry, &registration, g_broker_epoch);
  if (status != HA_OK) {
    (void)haip_connection_manager_close_slot(connections, slot_index);
    (void)ha_launch_registry_abort_match(
        launch_registry, &registration, g_broker_epoch);
    return status;
  }

  status = ha_launch_registry_bind_slot(
      launch_registry, &registration, g_broker_epoch,
      (uint32_t)slot_index);
  if (status != HA_OK) {
    (void)haip_connection_manager_close_slot(connections, slot_index);
    (void)ha_launch_registry_abort_match(
        launch_registry, &registration, g_broker_epoch);
    return status;
  }

  return HA_OK;
}

static ha_status_t broker_poll_once(
    const daemon_options_t *options,
    ha_launch_registry_t *launch_registry,
    ha_app_registry_t *app_registry,
    haip_connection_manager_t *connections) {
  struct pollfd descriptors[2];
  nfds_t count = 0u;
  int ready;

  if (!options->broker_configured) return HA_ERR_NOT_SUPPORTED;

  if (g_broker_control_fd < 0) {
    descriptors[count].fd = g_broker_listener_fd;
    descriptors[count].events = POLLIN;
    descriptors[count].revents = 0;
    count++;
  } else {
    descriptors[count].fd = g_broker_control_fd;
    descriptors[count].events = POLLIN;
    descriptors[count].revents = 0;
    count++;
  }

  ready = poll(descriptors, count, 0);
  if (ready < 0 && errno == EINTR) return HA_ERR_BUSY;
  if (ready < 0) return HA_ERR_IO;
  if (ready == 0) return HA_ERR_BUSY;

  if (g_broker_control_fd < 0 &&
      (descriptors[0].revents & POLLIN) != 0) {
    int control_fd = -1;
    ha_status_t status = ha_broker_linux_accept_control(
        g_broker_listener_fd,
        (uid_t)options->broker_uid,
        (gid_t)options->broker_gid,
        (uid_t)geteuid(),
        &control_fd);
    if (status == HA_ERR_BUSY) return HA_ERR_BUSY;
    if (status != HA_OK) return status;
    g_broker_control_fd = control_fd;
    g_broker_epoch = 0u;
    if (ha_secure_random_bytes(&g_broker_epoch, sizeof(g_broker_epoch)) != HA_OK ||
        g_broker_epoch == 0u) {
      broker_close_control_epoch(launch_registry);
      return HA_ERR_IO;
    }
    return HA_OK;
  }

  if (g_broker_control_fd >= 0 &&
      (descriptors[0].revents & (POLLHUP | POLLERR | POLLNVAL)) != 0) {
    broker_close_control_epoch(launch_registry);
    return HA_OK;
  }

  if (g_broker_control_fd >= 0 &&
      (descriptors[0].revents & POLLIN) != 0) {
    ha_status_t status = broker_accept_registration(
        options, launch_registry, app_registry, connections);
    if (status == HA_ERR_BUSY) return HA_ERR_BUSY;
    if (status != HA_OK) {
      (void)close(g_broker_control_fd);
      g_broker_control_fd = -1;
      broker_close_control_epoch(launch_registry);
      return status;
    }
  }
  return HA_OK;
}

static void request_stop(int signal_number) {
  (void)signal_number;
  g_stop_requested = 1;
}

static int copy_path(char *destination, size_t capacity, const char *source) {
  size_t length;
  if (destination == NULL || source == NULL) return 0;
  length = strlen(source);
  if (length == 0u || length >= capacity) return 0;
  memcpy(destination, source, length + 1u);
  return 1;
}

static void print_usage(const char *program) {
  (void)fprintf(stdout,
      "Usage: %s [--runtime-root PATH] [--socket-path PATH]\n"
      "       %s --app-registry-root PATH --app-registry-file NAME --registry-trusted-uid UID\n"
      "       %s [--broker-name NAME --broker-uid UID --broker-gid GID]\n"
      "       %s [--native-har-root PATH]\n"
      "       %s --help\n"
      "Runs the Runtime Daemon in the foreground.\n",
      program, program, program, program, program);
}

static int parse_u32(const char *text, uint32_t *out) {
  uint64_t value = 0u;
  size_t i = 0u;
  if (text == NULL || text[0] == '\0' || out == NULL) return 0;
  while (text[i] != '\0') {
    if (text[i] < '0' || text[i] > '9') return 0;
    value = value * UINT64_C(10) + (uint64_t)(unsigned)(text[i] - '0');
    if (value > UINT32_MAX) return 0;
    ++i;
  }
  *out = (uint32_t)value;
  return 1;
}

static int parse_options(int argc, char **argv, daemon_options_t *options) {
  int i;
  uid_t uid = geteuid();
  int written;
  memset(options, 0, sizeof(*options));
  written = snprintf(options->runtime_root, sizeof(options->runtime_root),
                     "/tmp/hyperapps-runtime-%lu", (unsigned long)uid);
  if (written < 0 || (size_t)written >= sizeof(options->runtime_root)) return 0;
  for (i = 1; i < argc; ++i) {
    if (strcmp(argv[i], "--help") == 0) {
      print_usage(argv[0]);
      return 2;
    }
    if (strcmp(argv[i], "--runtime-root") == 0 && i + 1 < argc) {
      if (!copy_path(options->runtime_root, sizeof(options->runtime_root), argv[++i])) return 0;
      continue;
    }
    if (strcmp(argv[i], "--socket-path") == 0 && i + 1 < argc) {
      if (!copy_path(options->socket_path, sizeof(options->socket_path), argv[++i])) return 0;
      continue;
    }
    if (strcmp(argv[i], "--app-registry-root") == 0 && i + 1 < argc) {
      if (!copy_path(options->registry_root, sizeof(options->registry_root), argv[++i])) return 0;
      continue;
    }
    if (strcmp(argv[i], "--app-registry-file") == 0 && i + 1 < argc) {
      if (!copy_path(options->registry_file, sizeof(options->registry_file), argv[++i])) return 0;
      continue;
    }
    if (strcmp(argv[i], "--registry-trusted-uid") == 0 && i + 1 < argc) {
      if (!parse_u32(argv[++i], &options->registry_trusted_uid)) return 0;
      options->registry_uid_configured = 1u;
      continue;
    }
    if (strcmp(argv[i], "--native-har-root") == 0 && i + 1 < argc) {
      if (!copy_path(options->native_har_root,
                     sizeof(options->native_har_root), argv[++i])) return 0;
      continue;
    }
    if (strcmp(argv[i], "--broker-name") == 0 && i + 1 < argc) {
      if (!copy_path(options->broker_name, sizeof(options->broker_name), argv[++i])) return 0;
      continue;
    }
    if (strcmp(argv[i], "--broker-uid") == 0 && i + 1 < argc) {
      uint32_t value;
      if (!parse_u32(argv[++i], &value)) return 0;
      options->broker_uid = (uid_t)value;
      continue;
    }
    if (strcmp(argv[i], "--broker-gid") == 0 && i + 1 < argc) {
      uint32_t value;
      if (!parse_u32(argv[++i], &value)) return 0;
      options->broker_gid = (gid_t)value;
      continue;
    }
    return 0;
  }
  if (options->registry_root[0] != '\0' ||
      options->registry_file[0] != '\0' ||
      options->registry_uid_configured != 0u) {
    if (options->registry_root[0] == '\0' ||
        options->registry_file[0] == '\0' ||
        options->registry_uid_configured == 0u) return 0;
    options->registry_configured = 1u;
  }
  {
    int broker_fields =
        (options->broker_name[0] != '\0') +
        (options->broker_uid != 0u) +
        (options->broker_gid != 0u);
    if (broker_fields != 0 && broker_fields != 3) return 0;
    if (broker_fields == 3) {
      if (options->broker_uid == (uid_t)geteuid()) return 0;
      options->broker_configured = 1u;
    }
  }
  if (options->socket_path[0] == '\0') {
    written = snprintf(options->socket_path, sizeof(options->socket_path),
                       "%s/daemon.sock", options->runtime_root);
    if (written < 0 || (size_t)written >= sizeof(options->socket_path)) return 0;
  }
  return 1;
}

static int path_is_direct_child(const char *root, const char *path) {
  size_t root_length = strlen(root);
  const char *remainder;
  if (strncmp(root, path, root_length) != 0 || path[root_length] != '/') return 0;
  remainder = path + root_length + 1u;
  return remainder[0] != '\0' && strchr(remainder, '/') == NULL;
}

static ha_status_t ensure_private_runtime_root(const char *path) {
  struct stat info;
  mode_t old_mask = umask(0077);
  int mkdir_result = mkdir(path, 0700);
  int mkdir_error = errno;
  (void)umask(old_mask);
  if (mkdir_result < 0 && mkdir_error != EEXIST) return HA_ERR_IO;
  if (lstat(path, &info) < 0 || !S_ISDIR(info.st_mode) ||
      info.st_uid != geteuid() || (info.st_mode & 0077) != 0) {
    return HA_ERR_PERMISSION;
  }
  return HA_OK;
}

static ha_status_t acquire_instance_lock(const char *root, int *out_lock_fd) {
  char path[DAEMON_PATH_CAPACITY];
  struct stat info;
  int written = snprintf(path, sizeof(path), "%s/daemon.lock", root);
  int fd;
  if (written < 0 || (size_t)written >= sizeof(path)) return HA_ERR_INVALID_ARGUMENT;
  fd = open(path, O_CREAT | O_RDWR | O_CLOEXEC
#ifdef O_NOFOLLOW
            | O_NOFOLLOW
#endif
            , 0600);
  if (fd < 0) return HA_ERR_IO;
  if (fstat(fd, &info) < 0 || !S_ISREG(info.st_mode) ||
      info.st_uid != geteuid() || (info.st_mode & 0077) != 0) {
    (void)close(fd);
    return HA_ERR_PERMISSION;
  }
  if (flock(fd, LOCK_EX | LOCK_NB) < 0) {
    (void)close(fd);
    return errno == EWOULDBLOCK ? HA_ERR_BUSY : HA_ERR_IO;
  }
  *out_lock_fd = fd;
  return HA_OK;
}

static ha_status_t remove_stale_socket(const char *path) {
  struct sockaddr_un address;
  struct stat before;
  struct stat after;
  int fd;
  size_t length = strlen(path);
  if (length >= sizeof(address.sun_path)) return HA_ERR_INVALID_ARGUMENT;
  if (lstat(path, &before) < 0) return errno == ENOENT ? HA_OK : HA_ERR_IO;
  if (!S_ISSOCK(before.st_mode) || before.st_uid != geteuid()) return HA_ERR_PERMISSION;
  fd = socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0) return HA_ERR_IO;
  memset(&address, 0, sizeof(address));
  address.sun_family = AF_UNIX;
  memcpy(address.sun_path, path, length + 1u);
  if (connect(fd, (const struct sockaddr *)&address,
              (socklen_t)(offsetof(struct sockaddr_un, sun_path) + length + 1u)) == 0) {
    (void)close(fd);
    return HA_ERR_BUSY;
  }
  {
    int connect_error = errno;
    (void)close(fd);
    if (connect_error != ECONNREFUSED && connect_error != ENOENT) return HA_ERR_IO;
  }
  if (lstat(path, &after) < 0) return errno == ENOENT ? HA_OK : HA_ERR_IO;
  if (!S_ISSOCK(after.st_mode) || after.st_uid != geteuid() ||
      before.st_dev != after.st_dev || before.st_ino != after.st_ino) {
    return HA_ERR_BUSY;
  }
  return unlink(path) == 0 || errno == ENOENT ? HA_OK : HA_ERR_IO;
}

/*
 * Resolve the kernel-authenticated peer only through installer-populated
 * UID/GID records. The client-supplied app_id is never used as authority.
 * Shared UID/GID mappings remain ambiguous and are rejected by the registry.
 */
static ha_status_t resolve_peer_identity(void *context,
                                         const haip_unix_peer_credentials_t *peer,
                                         char out_app_id[HAIP_APP_ID_MAX + 1u]) {
  daemon_service_context_t *service_context = (daemon_service_context_t *)context;
  if (service_context == NULL || service_context->app_registry == NULL ||
      peer == NULL) {
    return HA_ERR_PERMISSION;
  }
  return ha_app_registry_resolve_peer(service_context->app_registry,
                                      (uint32_t)peer->uid, (uint32_t)peer->gid,
                                      out_app_id);
}

static ha_status_t generate_session_id(void *context, uint64_t *out_session_id) {
  (void)context;
  if (out_session_id == NULL) return HA_ERR_INVALID_ARGUMENT;
  *out_session_id = 0u;
  if (ha_secure_random_bytes(out_session_id, sizeof(*out_session_id)) != HA_OK) {
    return HA_ERR_IO;
  }
  if (*out_session_id == 0u) *out_session_id = UINT64_C(1);
  return HA_OK;
}

static int extract_json_app_id(const char *json, size_t size,
                               char out_app_id[HA_NATIVE_HAR_APP_ID_MAX + 1u]) {
  static const char key[] = "\"app_id\":\"";
  const char *p;
  size_t i = 0u;
  if (json == NULL || size == 0u || out_app_id == NULL) return 0;
  p = NULL;
  if (size >= sizeof(key) - 1u) {
    size_t pos;
    for (pos = 0u; pos + sizeof(key) - 1u <= size; ++pos) {
      if (memcmp(json + pos, key, sizeof(key) - 1u) == 0) {
        p = json + pos + sizeof(key) - 1u;
        break;
      }
    }
  }
  if (p == NULL) return 0;
  out_app_id[0] = '\0';
  while ((size_t)(p - json) < size && i < HA_NATIVE_HAR_APP_ID_MAX &&
         *p != '"' && *p != '\0') {
    unsigned char ch = (unsigned char)*p++;
    if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
          (ch >= '0' && ch <= '9') || ch == '_' || ch == '-' || ch == '.'))
      return 0;
    out_app_id[i++] = (char)ch;
  }
  if (i == 0u || (size_t)(p - json) >= size || *p != '"') return 0;
  out_app_id[i] = '\0';
  return 1;
}

static ha_status_t daemon_launch_native_app(
    daemon_service_context_t *context,
    const char *request_json,
    size_t request_size,
    char *response_json,
    size_t response_capacity,
    size_t *out_response_size) {
  char app_id[HA_NATIVE_HAR_APP_ID_MAX + 1u];
  char executable[768];
  char *argv[2];
  ha_native_har_manifest_t manifest;
  ha_process_ref_t process;
  uint8_t nonce[HA_BROKER_LAUNCH_NONCE_SIZE];
  ha_status_t status;
  int written;

  if (context == NULL || context->native_har_manager == NULL ||
      context->process_supervisor == NULL ||
      context->launch_registry == NULL ||
      !extract_json_app_id(request_json, request_size, app_id))
    return HA_ERR_INVALID_ARGUMENT;

  status = ha_native_har_find(context->native_har_manager,
                              app_id, &manifest);
  if (status != HA_OK) return status;
  written = snprintf(executable, sizeof(executable), "%s/%s/%s",
                     context->native_har_manager->install_root,
                     app_id, manifest.executable);
  if (written < 0 || (size_t)written >= sizeof(executable))
    return HA_ERR_INVALID_ARGUMENT;

  status = ha_secure_random_bytes(nonce, sizeof(nonce));
  if (status != HA_OK) return status;

  argv[0] = executable;
  argv[1] = NULL;
  status = ha_process_start(context->process_supervisor,
                            executable, argv, &process);
  if (status != HA_OK) return status;

  status = ha_launch_registry_record(
      context->launch_registry, app_id,
      (uint32_t)context->process_supervisor->slots[process.slot_index].pid,
      nonce, UINT64_C(1));
  if (status != HA_OK) {
    (void)ha_process_stop(context->process_supervisor, process,
                          monotonic_time_ms(), 1000u);
    return status;
  }

  written = snprintf(response_json, response_capacity,
                     "{\"pid\":%u}", (unsigned)context->process_supervisor
                         ->slots[process.slot_index].pid);
  if (written < 0 || (size_t)written >= response_capacity)
    return HA_ERR_LIMIT;
  *out_response_size = (size_t)written;
  return HA_OK;
}

static void on_client_message(void *context,
                              haip_connection_manager_t *manager,
                              size_t slot_index,
                              const haip_message_t *message) {
  daemon_service_context_t *service_context = (daemon_service_context_t *)context;
  haip_connection_slot_t *slot;
  haip_message_t reply;
  ha_status_t status = HA_ERR_NOT_SUPPORTED;
  size_t response_size = 0u;
  const char *request_json = "{}";
  size_t request_size = 2u;

  if (manager == NULL || message == NULL || slot_index >= manager->slot_count ||
      service_context == NULL || service_context->router == NULL) return;
  slot = &manager->slots[slot_index];
  if (slot->fd < 0 || slot->session.state != HAIP_SESSION_AUTHENTICATED) return;

  memset(&reply, 0, sizeof(reply));
  reply.request_id = message->request_id;
  reply.session_id = slot->session.session_id;

  if (message->type == HAIP_MSG_PING) {
    reply.type = HAIP_MSG_PONG;
    (void)haip_connection_manager_send(manager, slot_index, &reply);
    return;
  }

  if (message->type == HAIP_MSG_REQUEST) {
    if (message->data_json != NULL && message->data_json_size > 0u) {
      request_json = message->data_json;
      request_size = message->data_json_size;
    }
    if (strcmp(message->service_id, "runtime.native") == 0 &&
        strcmp(message->method, "launch") == 0) {
      status = daemon_launch_native_app(
          service_context, request_json, request_size,
          g_response_buffers[slot_index],
          sizeof(g_response_buffers[slot_index]),
          &response_size);
      if (status == HA_OK) {
        reply.type = HAIP_MSG_RESPONSE;
        reply.data_json = g_response_buffers[slot_index];
        reply.data_json_size = response_size;
      }
    } else {
      status = ha_service_router_dispatch(service_context->router,
        slot->trusted_app_id, message->service_id, message->method,
        request_json, request_size, monotonic_time_ms(),
        g_response_buffers[slot_index], sizeof(g_response_buffers[slot_index]),
        &response_size);
      if (status == HA_OK) {
        reply.type = HAIP_MSG_RESPONSE;
        reply.data_json = g_response_buffers[slot_index];
        reply.data_json_size = response_size;
      }
    }
  } else if (message->type == HAIP_MSG_CANCEL) {
    status = HA_ERR_CANCELLED;
  }

  if (status != HA_OK) {
    int written;
    reply.type = HAIP_MSG_ERROR;
    written = snprintf(g_error_buffers[slot_index],
                       sizeof(g_error_buffers[slot_index]),
                       "{\"status\":%ld}", (long)status);
    if (written < 0 || (size_t)written >= sizeof(g_error_buffers[slot_index])) return;
    reply.data_json = g_error_buffers[slot_index];
    reply.data_json_size = (size_t)written;
  }
  (void)haip_connection_manager_send(manager, slot_index, &reply);
}

static int install_signal_handlers(void) {
  struct sigaction action;
  memset(&action, 0, sizeof(action));
  action.sa_handler = request_stop;
  if (sigemptyset(&action.sa_mask) < 0) return 0;
  if (sigaction(SIGINT, &action, NULL) < 0) return 0;
  if (sigaction(SIGTERM, &action, NULL) < 0) return 0;
  return 1;
}

int main(int argc, char **argv) {
  daemon_options_t options;
  ha_runtime_config_t runtime_config = HA_RUNTIME_CONFIG_INIT;
  ha_runtime_t *runtime = NULL;
  ha_service_manager_t service_manager;
  ha_service_entry_t service_entries[16];
  ha_service_policy_t service_policy;
  ha_service_permission_t permission_entries[DAEMON_PERMISSION_CAPACITY];
  ha_app_registry_t app_registry;
  ha_app_record_t app_records[DAEMON_APP_REGISTRY_CAPACITY];
  ha_app_component_t app_components[DAEMON_APP_COMPONENT_CAPACITY];
  uint8_t app_registry_scratch[DAEMON_REGISTRY_SCRATCH_SIZE];
  size_t app_count = 0u;
  size_t component_count = 0u;
  ha_service_router_t service_router;
  daemon_service_context_t service_context;
  haip_unix_server_t server;
  haip_connection_manager_t connections;
  int lock_fd = -1;
  size_t i;
  ha_status_t status;
  int parse_result = parse_options(argc, argv, &options);
  int exit_code = EXIT_FAILURE;

  if (parse_result == 2) return EXIT_SUCCESS;
  if (parse_result == 0 || !path_is_direct_child(options.runtime_root, options.socket_path)) {
    print_usage(argv[0]);
    return EXIT_FAILURE;
  }
  haip_unix_server_init(&server);
  memset(&connections, 0, sizeof(connections));
  status = ensure_private_runtime_root(options.runtime_root);
  if (status != HA_OK) {
    (void)fprintf(stderr, "runtime: unsafe or unavailable runtime root (%d)\n", status);
    goto cleanup;
  }
  status = acquire_instance_lock(options.runtime_root, &lock_fd);
  if (status != HA_OK) {
    (void)fprintf(stderr, "runtime: another daemon may already be active (%d)\n", status);
    goto cleanup;
  }
  status = remove_stale_socket(options.socket_path);
  if (status != HA_OK) {
    (void)fprintf(stderr, "runtime: cannot safely prepare socket path (%d)\n", status);
    goto cleanup;
  }
  status = ha_runtime_create(&runtime_config, &runtime);
  if (status != HA_OK) goto cleanup;
  status = ha_runtime_start(runtime);
  if (status != HA_OK) goto cleanup;
  status = ha_launch_registry_init(&g_launch_registry, g_launch_entries,
                                   DAEMON_LAUNCH_CAPACITY);
  if (status != HA_OK) goto cleanup;
  status = ha_process_supervisor_init(&g_process_supervisor, g_process_slots,
                                      DAEMON_PROCESS_CAPACITY);
  if (status != HA_OK) goto cleanup;
  g_process_context.launch_registry = &g_launch_registry;
  g_process_context.process_supervisor = &g_process_supervisor;
  status = ha_process_supervisor_set_exit_callback(
      &g_process_supervisor, on_process_exit, &g_process_context);
  if (status != HA_OK) goto cleanup;
  if (options.native_har_root[0] != '\0') {
    status = ha_native_har_manager_init(
        &g_native_har_manager, g_native_har_manifests,
        DAEMON_NATIVE_HAR_CAPACITY, options.native_har_root,
        (uint32_t)geteuid());
    if (status != HA_OK) goto cleanup;
    status = daemon_register_native_hars(&g_native_har_manager);
    if (status != HA_OK) goto cleanup;
  }
  status = ha_service_manager_init(&service_manager, service_entries,
                                   sizeof(service_entries) / sizeof(service_entries[0]));
  if (status != HA_OK) goto cleanup;
  status = ha_service_policy_init(&service_policy, permission_entries,
                                  DAEMON_PERMISSION_CAPACITY);
  if (status != HA_OK) goto cleanup;
  status = ha_service_router_init(&service_router, &service_manager,
                                  ha_service_policy_authorize, &service_policy);
  if (status != HA_OK) goto cleanup;
  service_context.router = &service_router;
  service_context.launch_registry = &g_launch_registry;
  service_context.process_supervisor = &g_process_supervisor;
  service_context.native_har_manager =
      options.native_har_root[0] != '\0' ? &g_native_har_manager : NULL;
  status = ha_app_registry_init(&app_registry, app_records,
                                DAEMON_APP_REGISTRY_CAPACITY);
  if (status != HA_OK) goto cleanup;
  service_context.app_registry = &app_registry;
  if (options.registry_configured != 0u) {
    status = ha_app_registry_load_file(
        options.registry_root, options.registry_file,
        options.registry_trusted_uid, &app_registry, app_records,
        DAEMON_APP_REGISTRY_CAPACITY, app_components,
        DAEMON_APP_COMPONENT_CAPACITY, &app_count, &component_count,
        app_registry_scratch, sizeof(app_registry_scratch));
    if (status != HA_OK) {
      (void)fprintf(stderr,
          "runtime: trusted app registry rejected (%d); Broker/ordinary identity mode remains fail-closed\n",
          status);
      goto cleanup;
    }
  }

  if (!install_signal_handlers()) {
    (void)fprintf(stderr, "runtime: failed to install signal handlers\n");
    goto cleanup;
  }
  {
    mode_t old_mask = umask(0077);
    status = haip_unix_server_open(&server, options.socket_path, 8);
    (void)umask(old_mask);
  }
  if (status != HA_OK) {
    (void)fprintf(stderr, "runtime: failed to open IPC listener (%d)\n", status);
    goto cleanup;
  }
  for (i = 0u; i < DAEMON_MAX_CLIENTS; ++i) {
    status = haip_connection_slot_init(&g_slots[i],
        g_rx_buffers[i], sizeof(g_rx_buffers[i]),
        g_tx_buffers[i], sizeof(g_tx_buffers[i]), DAEMON_MAX_FRAME_SIZE);
    if (status != HA_OK) goto cleanup;
  }
  status = haip_connection_manager_init(&connections, &server, g_slots,
      DAEMON_MAX_CLIENTS, DAEMON_MAX_FRAME_SIZE,
      resolve_peer_identity, generate_session_id, on_client_message, &service_context);
  if (status != HA_OK) goto cleanup;
  status = haip_connection_manager_set_close_callback(
      &connections, on_haip_close, &service_context);
  if (status != HA_OK) goto cleanup;
  if (options.broker_configured != 0u) {
    status = ha_broker_linux_open_control_listener(
        options.broker_name, 4, &g_broker_listener_fd);
    if (status != HA_OK) {
      (void)fprintf(stderr,
          "runtime: failed to open authenticated Broker listener (%d)\n",
          status);
      goto cleanup;
    }
  }
  if (options.registry_configured != 0u) {
    (void)fprintf(stderr,
        "runtime: started; socket=%s; trusted_app_records=%zu; components=%zu; Broker mode=%s\n",
        options.socket_path, app_count, component_count,
        options.broker_configured != 0u ? "enabled" : "disabled");
  } else {
    (void)fprintf(stderr,
        "runtime: started; socket=%s; no trusted app registry configured; Broker and ordinary clients remain rejected\n",
        options.socket_path);
  }
  exit_code = EXIT_SUCCESS;
  while (g_stop_requested == 0) {
    status = haip_connection_manager_poll_once(&connections, 250);
    if (options.broker_configured != 0u) {
      ha_status_t broker_status = broker_poll_once(
          &options, &g_launch_registry, &app_registry, &connections);
      if (broker_status != HA_OK &&
          broker_status != HA_ERR_BUSY &&
          broker_status != HA_ERR_NOT_SUPPORTED) {
        (void)fprintf(stderr,
            "runtime: Broker control poll failed (%d)\n", broker_status);
      }
    }
    {
      size_t reaped_count = 0u;
      ha_status_t process_status = ha_process_supervisor_poll(
          &g_process_supervisor, monotonic_time_ms(), &reaped_count);
      if (process_status != HA_OK) {
        (void)fprintf(stderr, "runtime: process supervisor poll failed (%d)\n",
                      process_status);
      }
    }
    {
      size_t stopped_count = 0u;
      ha_status_t collect_status = ha_service_collect_idle(
          &service_manager, monotonic_time_ms(), &stopped_count);
      if (collect_status != HA_OK) {
        (void)fprintf(stderr, "runtime: service idle collection failed (%d)\n", collect_status);
      }
    }
    if (status != HA_OK && status != HA_ERR_BUSY) {
      (void)fprintf(stderr, "runtime: IPC poll failed (%d)\n", status);
      exit_code = EXIT_FAILURE;
      break;
    }
  }

cleanup:
  broker_close_control_epoch(&g_launch_registry);
  if (g_broker_listener_fd >= 0) {
    (void)close(g_broker_listener_fd);
    g_broker_listener_fd = -1;
  }
  haip_connection_manager_close_all(&connections);
  (void)haip_unix_server_close(&server);
  if (runtime != NULL) {
    (void)ha_runtime_stop(runtime);
    ha_runtime_destroy(runtime);
  }
  if (lock_fd >= 0) {
    (void)flock(lock_fd, LOCK_UN);
    (void)close(lock_fd);
  }
  if (exit_code == EXIT_SUCCESS) (void)fprintf(stderr, "runtime: stopped cleanly\n");
  return exit_code;
}
