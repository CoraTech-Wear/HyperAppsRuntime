#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "hyperapps/haip.h"
#include "hyperapps/haip_message.h"

static void write_all(int fd, const void *buffer, size_t size) {
  const unsigned char *bytes = (const unsigned char *)buffer;
  size_t used = 0u;
  while (used < size) {
    ssize_t count = write(fd, bytes + used, size - used);
    assert(count > 0);
    used += (size_t)count;
  }
}

static void read_all(int fd, void *buffer, size_t size) {
  unsigned char *bytes = (unsigned char *)buffer;
  size_t used = 0u;
  while (used < size) {
    ssize_t count = read(fd, bytes + used, size - used);
    assert(count > 0);
    used += (size_t)count;
  }
}

static void send_daemon_message(int fd, const haip_message_t *message) {
  char json[2048];
  uint8_t header[HAIP_HEADER_SIZE];
  size_t json_size = 0u;
  assert(haip_message_encode(message, json, sizeof(json), &json_size) == HA_OK);
  assert(haip_encode_header((uint32_t)json_size, 2048u, header) == HA_OK);
  write_all(fd, header, sizeof(header));
  write_all(fd, json, json_size);
}

static haip_message_t receive_daemon_message(int fd) {
  uint8_t header[HAIP_HEADER_SIZE];
  uint32_t json_size = 0u;
  char json[2048];
  haip_message_t message;
  read_all(fd, header, sizeof(header));
  assert(haip_decode_header(header, 2048u, &json_size) == HA_OK);
  assert(json_size <= sizeof(json));
  read_all(fd, json, (size_t)json_size);
  assert(haip_message_decode(json, (size_t)json_size, &message) == HA_OK);
  return message;
}

static pid_t spawn_daemon(const char *program, const char *root) {
  pid_t child = fork();
  assert(child >= 0);
  if (child == 0) {
    execl(program, program, "--runtime-root", root, (char *)NULL);
    _exit(127);
  }
  return child;
}

int main(int argc, char **argv) {
  char template_path[] = "/tmp/ha-daemon-test-XXXXXX";
  char registry_dir[] = "/tmp/ha-daemon-registry-XXXXXX";
  char native_har_template[] = "/tmp/ha-daemon-har-XXXXXX";
  char native_app_dir[512];
  char native_bin_dir[512];
  char native_manifest[512];
  char native_script[512];
  char registry_path[512];
  char socket_path[512];
  struct stat info;
  pid_t first;
  pid_t second;
  int status;
  int attempts;
  assert(argc == 2);
  assert(mkdtemp(template_path) != NULL);
  assert(mkdtemp(registry_dir) != NULL);
  assert(mkdtemp(native_har_template) != NULL);
  (void)snprintf(native_app_dir, sizeof(native_app_dir),
                 "%s/demo.app", native_har_template);
  (void)snprintf(native_bin_dir, sizeof(native_bin_dir),
                 "%s/bin", native_app_dir);
  assert(mkdir(native_app_dir, 0700) == 0);
  assert(mkdir(native_bin_dir, 0700) == 0);
  (void)snprintf(native_manifest, sizeof(native_manifest),
                 "%s/manifest.txt", native_app_dir);
  (void)snprintf(native_script, sizeof(native_script),
                 "%s/bin/demo", native_app_dir);
  {
    int fd = open(native_manifest,
        O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
    const char manifest[] =
        "HAPKG 1\n"
        "APP demo.app 1.0.0\n"
        "NATIVE demo.component 1 0 bin/demo "
        "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\n"
        "END 0\n";
    assert(fd >= 0);
    assert(write(fd, manifest, sizeof(manifest) - 1u) ==
           (ssize_t)(sizeof(manifest) - 1u));
    assert(close(fd) == 0);
  }
  {
    int fd = open(native_script,
        O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0700);
    const char script[] = "#!/bin/sh\nexit 0\n";
    assert(fd >= 0);
    assert(write(fd, script, sizeof(script) - 1u) ==
           (ssize_t)(sizeof(script) - 1u));
    assert(close(fd) == 0);
  }
  (void)snprintf(registry_path, sizeof(registry_path),
                 "%s/apps.registry", registry_dir);
  {
    char registry_record[512];
    int registry_fd;
    int written;
    written = snprintf(registry_record, sizeof(registry_record),
        "HAREG 1\n"
        "APP org.example.test %lu %lu 1 "
        "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa "
        "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb\n"
        "END 1 0\n",
        (unsigned long)geteuid(), (unsigned long)getegid());
    assert(written > 0 && (size_t)written < sizeof(registry_record));
    registry_fd = open(registry_path,
        O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
    assert(registry_fd >= 0);
    assert(write(registry_fd, registry_record, (size_t)written) ==
           (ssize_t)written);
    assert(close(registry_fd) == 0);
  }
  {
    pid_t registry_child = fork();
    assert(registry_child >= 0);
    if (registry_child == 0) {
      char trusted_uid[32];
      (void)snprintf(trusted_uid, sizeof(trusted_uid),
                     "%lu", (unsigned long)geteuid());
      execl(argv[1], argv[1],
            "--runtime-root", template_path,
            "--app-registry-root", registry_dir,
            "--app-registry-file", "apps.registry",
            "--registry-trusted-uid", trusted_uid,
            "--native-har-root", native_har_template,
            (char *)NULL);
      _exit(127);
    }
    first = registry_child;
  }
  (void)snprintf(socket_path, sizeof(socket_path), "%s/daemon.sock", template_path);
  for (attempts = 0; attempts < 100; ++attempts) {
    if (lstat(socket_path, &info) == 0) break;
    { struct timespec delay = {0, 20000000L}; (void)nanosleep(&delay, NULL); }
  }
  assert(attempts < 100);
  assert(S_ISSOCK(info.st_mode));

  {
    int client_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    struct sockaddr_un address;
    haip_message_t hello;
    haip_message_t welcome;
    haip_message_t ping;
    haip_message_t pong;
    haip_message_t launch;
    haip_message_t launch_reply;
    assert(client_fd >= 0);
    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    assert(strlen(socket_path) < sizeof(address.sun_path));
    (void)strncpy(address.sun_path, socket_path, sizeof(address.sun_path) - 1u);
    address.sun_path[sizeof(address.sun_path) - 1u] = '\0';
    assert(connect(client_fd, (const struct sockaddr *)&address,
                   (socklen_t)(offsetof(struct sockaddr_un, sun_path) +
                               strlen(socket_path) + 1u)) == 0);

    memset(&hello, 0, sizeof(hello));
    hello.type = HAIP_MSG_HELLO;
    (void)strncpy(hello.app_id, "org.example.test", HAIP_APP_ID_MAX);
    send_daemon_message(client_fd, &hello);
    welcome = receive_daemon_message(client_fd);
    assert(welcome.type == HAIP_MSG_WELCOME);
    assert(welcome.session_id != 0u);

    memset(&ping, 0, sizeof(ping));
    ping.type = HAIP_MSG_PING;
    ping.request_id = 42u;
    ping.session_id = welcome.session_id;
    send_daemon_message(client_fd, &ping);
    pong = receive_daemon_message(client_fd);
    assert(pong.type == HAIP_MSG_PONG);
    assert(pong.request_id == 42u);
    assert(pong.session_id == welcome.session_id);

    memset(&launch, 0, sizeof(launch));
    launch.type = HAIP_MSG_REQUEST;
    launch.request_id = 43u;
    launch.session_id = welcome.session_id;
    (void)strncpy(launch.service_id, "runtime.native",
                  HAIP_SERVICE_ID_MAX);
    (void)strncpy(launch.method, "launch", HAIP_METHOD_MAX);
    launch.data_json = "{\"app_id\":\"demo.app\"}";
    launch.data_json_size = strlen(launch.data_json);
    send_daemon_message(client_fd, &launch);
    launch_reply = receive_daemon_message(client_fd);
    assert(launch_reply.type == HAIP_MSG_RESPONSE);
    assert(launch_reply.request_id == 43u);
    assert(launch_reply.session_id == welcome.session_id);
    assert(launch_reply.data_json != NULL);
    assert(strstr(launch_reply.data_json, "\"pid\":") != NULL);
    assert(close(client_fd) == 0);
  }

  second = spawn_daemon(argv[1], template_path);
  assert(waitpid(second, &status, 0) == second);
  assert(WIFEXITED(status) && WEXITSTATUS(status) != 0);

  assert(kill(first, SIGTERM) == 0);
  assert(waitpid(first, &status, 0) == first);
  assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
  assert(lstat(socket_path, &info) < 0 && errno == ENOENT);

  (void)snprintf(socket_path, sizeof(socket_path), "%s/daemon.lock", template_path);
  assert(unlink(socket_path) == 0);
  assert(rmdir(template_path) == 0);
  assert(unlink(native_script) == 0);
  assert(rmdir(native_bin_dir) == 0);
  assert(unlink(native_manifest) == 0);
  assert(rmdir(native_app_dir) == 0);
  assert(rmdir(native_har_template) == 0);
  assert(unlink(registry_path) == 0);
  assert(rmdir(registry_dir) == 0);
  puts("Runtime Daemon lifecycle integration tests passed");
  return 0;
}
