#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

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
  char socket_path[512];
  struct stat info;
  pid_t first;
  pid_t second;
  int status;
  int attempts;
  assert(argc == 2);
  assert(mkdtemp(template_path) != NULL);
  first = spawn_daemon(argv[1], template_path);
  (void)snprintf(socket_path, sizeof(socket_path), "%s/daemon.sock", template_path);
  for (attempts = 0; attempts < 100; ++attempts) {
    if (lstat(socket_path, &info) == 0) break;
    { struct timespec delay = {0, 20000000L}; (void)nanosleep(&delay, NULL); }
  }
  assert(attempts < 100);
  assert(S_ISSOCK(info.st_mode));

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
  puts("Runtime Daemon lifecycle integration tests passed");
  return 0;
}
