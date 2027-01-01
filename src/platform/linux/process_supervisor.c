#define _GNU_SOURCE
#include "hyperapps/process_supervisor.h"

#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/resource.h>

extern char **environ;

static ha_status_t validate_process_options(const ha_process_start_options_t *options) {
  size_t i;
  if (options == NULL) return HA_OK;
  if (options->struct_size < sizeof(*options)) return HA_ERR_INVALID_ARGUMENT;
  if (options->inherited_fd_count > HA_PROCESS_INHERITED_FD_MAX) return HA_ERR_LIMIT;
  if (options->inherited_fd_count != 0u && options->inherited_fds == NULL)
    return HA_ERR_INVALID_ARGUMENT;
  for (i = 0u; i < options->inherited_fd_count; ++i) {
    int fd = options->inherited_fds[i];
    int flags;
    if (fd < 3) return HA_ERR_INVALID_ARGUMENT;
    flags = fcntl(fd, F_GETFD, 0);
    if (flags < 0) return HA_ERR_IO;
    if ((flags & FD_CLOEXEC) != 0) return HA_ERR_PERMISSION;
  }
  if (options->environment != NULL) {
    for (i = 0u; options->environment[i] != NULL; ++i) {
      if (options->environment[i][0] == '\0') return HA_ERR_INVALID_ARGUMENT;
    }
  }
  return HA_OK;
}

static int fd_is_inherited(const ha_process_start_options_t *options, int fd) {
  size_t i;
  if (options == NULL) return 0;
  for (i = 0u; i < options->inherited_fd_count; ++i) {
    if (options->inherited_fds[i] == fd) return 1;
  }
  return 0;
}

static void close_child_fds(int pipe_write_fd,
                            const ha_process_start_options_t *options) {
  long limit = sysconf(_SC_OPEN_MAX);
  int fd;
  if (limit < 0) limit = 1024;
  if (limit > 1048576) limit = 1048576;
  for (fd = 3; fd < (int)limit; ++fd) {
    if (fd == pipe_write_fd || fd_is_inherited(options, fd)) continue;
    (void)close(fd);
  }
}

static ha_process_slot_t *resolve_process(ha_process_supervisor_t *s, ha_process_ref_t ref) {
  ha_process_slot_t *slot;
  if (ref.slot_index >= s->capacity) return NULL;
  slot = &s->slots[ref.slot_index];
  if (slot->state == HA_PROCESS_EMPTY || slot->generation != ref.generation) return NULL;
  return slot;
}

ha_status_t ha_process_supervisor_init(ha_process_supervisor_t *s,
                                       ha_process_slot_t *slots, size_t capacity) {
  size_t i;
  if (s == NULL || slots == NULL || capacity == 0u || capacity > (size_t)UINT32_MAX ||
      capacity > SIZE_MAX / sizeof(*slots))
    return HA_ERR_INVALID_ARGUMENT;
  memset(s, 0, sizeof(*s));
  memset(slots, 0, capacity * sizeof(*slots));
  for (i = 0u; i < capacity; ++i) slots[i].generation = 1u;
  s->slots = slots;
  s->capacity = capacity;
  s->initialized = 1u;
  return HA_OK;
}

ha_status_t ha_process_supervisor_set_exit_callback(
    ha_process_supervisor_t *s,
    ha_process_exit_callback_t callback,
    void *context) {
  if (s == NULL || s->initialized == 0u) return HA_ERR_INVALID_ARGUMENT;
  s->exit_callback = callback;
  s->exit_callback_context = context;
  return HA_OK;
}

ha_status_t ha_process_start(ha_process_supervisor_t *supervisor,
                             const char *executable,
                             char *const argv[],
                             ha_process_ref_t *out_process) {
  return ha_process_start_ex(supervisor, executable, argv, NULL, out_process);
}

ha_status_t ha_process_start_ex(ha_process_supervisor_t *s,
                                const char *executable,
                                char *const argv[],
                                const ha_process_start_options_t *options,
                                ha_process_ref_t *out_process) {
  struct stat info;
  size_t i;
  int pipefd[2];
  pid_t pid;
  int child_errno = 0;
  size_t child_errno_offset = 0u;
  ssize_t n;
  ha_process_slot_t *slot = NULL;
  if (s == NULL || executable == NULL || argv == NULL || argv[0] == NULL ||
      out_process == NULL || s->initialized == 0u || executable[0] != '/')
    return HA_ERR_INVALID_ARGUMENT;
  {
    ha_status_t options_status = validate_process_options(options);
    if (options_status != HA_OK) return options_status;
  }
  out_process->slot_index = 0u;
  out_process->generation = 0u;
  if (stat(executable, &info) < 0 || !S_ISREG(info.st_mode) || access(executable, X_OK) < 0)
    return HA_ERR_PERMISSION;
  for (i = 0u; i < s->capacity; ++i) {
    if (s->slots[i].state == HA_PROCESS_EMPTY) { slot = &s->slots[i]; break; }
  }
  if (slot == NULL) return HA_ERR_LIMIT;
  /*
   * Use pipe2 through the Linux syscall ABI so CLOEXEC is set atomically
   * without depending on a newer libc wrapper (important for uClibc targets).
   */
#if defined(SYS_pipe2)
  if (syscall(SYS_pipe2, pipefd, O_CLOEXEC) < 0) return HA_ERR_IO;
#else
  errno = ENOSYS;
  return HA_ERR_IO;
#endif
  pid = fork();
  if (pid < 0) {
    (void)close(pipefd[0]); (void)close(pipefd[1]); return HA_ERR_IO;
  }
  if (pid == 0) {
    (void)close(pipefd[0]);
    close_child_fds(pipefd[1], options);
    if (options != NULL && options->working_directory != NULL) {
      if (options->working_directory[0] != '/' ||
          chdir(options->working_directory) != 0) _exit(127);
    }
    if (options != NULL && options->environment != NULL)
      execve(executable, argv, options->environment);
    else
      execve(executable, argv, environ);
    child_errno = errno;
    child_errno_offset = 0u;
    while (child_errno_offset < sizeof(child_errno)) {
      ssize_t written = write(pipefd[1],
          (const unsigned char *)&child_errno + child_errno_offset,
          sizeof(child_errno) - child_errno_offset);
      if (written > 0) {
        child_errno_offset += (size_t)written;
        continue;
      }
      if (written < 0 && errno == EINTR) continue;
      break;
    }
    _exit(127);
  }
  (void)close(pipefd[1]);
  /*
   * EOF with zero bytes means exec() closed the CLOEXEC pipe successfully.
   * Any bytes (complete errno or truncated protocol) mean launch failure.
   */
  do {
    n = read(pipefd[0],
        (unsigned char *)&child_errno + child_errno_offset,
        sizeof(child_errno) - child_errno_offset);
    if (n > 0) child_errno_offset += (size_t)n;
  } while ((n > 0 && child_errno_offset < sizeof(child_errno)) ||
           (n < 0 && errno == EINTR));
  (void)close(pipefd[0]);
  if (n < 0 || child_errno_offset != 0u) {
    int wait_status;
    if (n < 0) (void)kill(pid, SIGKILL);
    while (waitpid(pid, &wait_status, 0) < 0 && errno == EINTR) { }
    return HA_ERR_IO;
  }
  slot->pid = pid;
  slot->state = HA_PROCESS_RUNNING;
  slot->exit_code = 0;
  slot->term_signal = 0;
  slot->stop_deadline_ms = 0u;
  out_process->slot_index = (uint32_t)i;
  out_process->generation = slot->generation;
  return HA_OK;
}

ha_status_t ha_process_stop(ha_process_supervisor_t *s, ha_process_ref_t ref,
                            uint64_t now_ms, uint64_t grace_ms) {
  ha_process_slot_t *slot;
  if (s == NULL || s->initialized == 0u) return HA_ERR_INVALID_ARGUMENT;
  slot = resolve_process(s, ref);
  if (slot == NULL) return HA_ERR_NOT_FOUND;
  if (slot->state == HA_PROCESS_EXITED) return HA_OK;
  if (slot->state == HA_PROCESS_STOPPING) return HA_OK;
  if (kill(slot->pid, SIGTERM) < 0 && errno != ESRCH) return HA_ERR_IO;
  slot->state = HA_PROCESS_STOPPING;
  slot->stop_deadline_ms = UINT64_MAX - now_ms < grace_ms ? UINT64_MAX : now_ms + grace_ms;
  return HA_OK;
}

ha_status_t ha_process_supervisor_poll(ha_process_supervisor_t *s, uint64_t now_ms,
                                       size_t *out_reaped_count) {
  size_t i, reaped = 0u;
  if (s == NULL || out_reaped_count == NULL || s->initialized == 0u)
    return HA_ERR_INVALID_ARGUMENT;
  *out_reaped_count = 0u;
  for (i = 0u; i < s->capacity; ++i) {
    ha_process_slot_t *slot = &s->slots[i];
    int status;
    pid_t result;
    if (slot->state != HA_PROCESS_RUNNING && slot->state != HA_PROCESS_STOPPING) continue;
    if (slot->state == HA_PROCESS_STOPPING && now_ms >= slot->stop_deadline_ms) {
      if (kill(slot->pid, SIGKILL) < 0 && errno != ESRCH) return HA_ERR_IO;
      slot->stop_deadline_ms = UINT64_MAX;
    }
    do { result = waitpid(slot->pid, &status, WNOHANG); } while (result < 0 && errno == EINTR);
    if (result == 0) continue;
    if (result < 0) {
      if (errno == ECHILD) {
        pid_t exited_pid = slot->pid;
        slot->state = HA_PROCESS_EXITED;
        slot->term_signal = 0;
        slot->exit_code = -1;
        slot->pid = (pid_t)-1;
        if (s->exit_callback != NULL) s->exit_callback(exited_pid, s->exit_callback_context);
        ++reaped;
        continue;
      }
      return HA_ERR_IO;
    }
    if (WIFEXITED(status)) { slot->exit_code = WEXITSTATUS(status); slot->term_signal = 0; }
    else if (WIFSIGNALED(status)) { slot->exit_code = -1; slot->term_signal = WTERMSIG(status); }
    else continue;
    {
      pid_t exited_pid = slot->pid;
      slot->state = HA_PROCESS_EXITED;
      slot->pid = (pid_t)-1;
      slot->stop_deadline_ms = 0u;
      if (s->exit_callback != NULL) s->exit_callback(exited_pid, s->exit_callback_context);
    }
    ++reaped;
  }
  *out_reaped_count = reaped;
  return HA_OK;
}

ha_status_t ha_process_get_status(ha_process_supervisor_t *s, ha_process_ref_t ref,
                                  ha_process_state_t *out_state, int *out_exit_code,
                                  int *out_term_signal) {
  ha_process_slot_t *slot;
  if (s == NULL || out_state == NULL || out_exit_code == NULL || out_term_signal == NULL ||
      s->initialized == 0u) return HA_ERR_INVALID_ARGUMENT;
  slot = resolve_process(s, ref);
  if (slot == NULL) return HA_ERR_NOT_FOUND;
  *out_state = slot->state;
  *out_exit_code = slot->exit_code;
  *out_term_signal = slot->term_signal;
  return HA_OK;
}

ha_status_t ha_process_release(ha_process_supervisor_t *s, ha_process_ref_t ref) {
  ha_process_slot_t *slot;
  uint32_t generation;
  if (s == NULL || s->initialized == 0u) return HA_ERR_INVALID_ARGUMENT;
  slot = resolve_process(s, ref);
  if (slot == NULL) return HA_ERR_NOT_FOUND;
  if (slot->state != HA_PROCESS_EXITED) return HA_ERR_BUSY;
  generation = slot->generation + 1u;
  if (generation == 0u) generation = 1u;
  memset(slot, 0, sizeof(*slot));
  slot->generation = generation;
  return HA_OK;
}
