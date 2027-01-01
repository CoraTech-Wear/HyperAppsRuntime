#define _POSIX_C_SOURCE 200809L
#include "hyperapps/process_supervisor.h"
#include "hyperapps/launch_registry.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string.h>
#include <time.h>

static void revoke_launch_on_exit(pid_t pid, void *context) {
  ha_launch_registry_t *registry = (ha_launch_registry_t *)context;
  size_t revoked = ha_launch_registry_revoke_pid(registry, (uint32_t)pid);
  assert(revoked <= 1u);
}

int main(void) {
  ha_process_supervisor_t supervisor;
  ha_process_slot_t slots[2];
  ha_process_ref_t process;
  ha_launch_registry_t registry;
  ha_launch_entry_t launch_entries[2];
  uint8_t nonce[HA_BROKER_LAUNCH_NONCE_SIZE] = {9u};
  ha_process_state_t state;
  int exit_code, term_signal;
  pid_t original_pid;
  size_t reaped;
  char *args[] = {"/bin/sleep", "30", NULL};

  assert(ha_process_supervisor_init(&supervisor, slots, 2u) == HA_OK);
  assert(ha_process_supervisor_init(&supervisor, slots,
      SIZE_MAX / sizeof(slots[0]) + 1u) == HA_ERR_INVALID_ARGUMENT);
  assert(ha_launch_registry_init(&registry, launch_entries, 2u) == HA_OK);
  assert(ha_process_supervisor_set_exit_callback(&supervisor, revoke_launch_on_exit, &registry) == HA_OK);
  assert(ha_process_start(&supervisor, "/bin/sleep", args, &process) == HA_OK);
  assert(ha_process_get_status(&supervisor, process, &state, &exit_code, &term_signal) == HA_OK);
  assert(state == HA_PROCESS_RUNNING);
  original_pid = slots[process.slot_index].pid;
  assert(ha_launch_registry_record(&registry, "org.example.test", (uint32_t)original_pid, nonce, 1u) == HA_OK);
  assert(ha_process_stop(&supervisor, process, 100u, 1000u) == HA_OK);
  assert(ha_process_stop(&supervisor, process, 101u, 1000u) == HA_OK);
  for (unsigned i = 0u; i < 50u; ++i) {
    assert(ha_process_supervisor_poll(&supervisor, 102u + (uint64_t)i, &reaped) == HA_OK);
    if (reaped != 0u) break;
    { struct timespec delay = {0, 10000000L}; (void)nanosleep(&delay, NULL); }
  }
  assert(ha_process_get_status(&supervisor, process, &state, &exit_code, &term_signal) == HA_OK);
  assert(state == HA_PROCESS_EXITED);
  assert(ha_launch_registry_revoke_pid(&registry, (uint32_t)original_pid) == 0u);
  assert(term_signal != 0 || exit_code >= 0);
  assert(ha_process_release(&supervisor, process) == HA_OK);
  assert(ha_process_get_status(&supervisor, process, &state, &exit_code, &term_signal) == HA_ERR_NOT_FOUND);

  assert(ha_process_start(&supervisor, "/definitely/not/a/program", args, &process) == HA_ERR_PERMISSION);

  /*
   * An executable regular file with an invalid format passes the preflight
   * stat/access checks but execv() fails. The CLOEXEC error pipe must report
   * that failure instead of treating an interrupted/short errno write as
   * successful process startup.
   */
  {
    char bad_path[] = "/tmp/ha-process-invalid-XXXXXX";
    char *bad_args[2];
    const char invalid_contents[] = "not an executable format\n";
    int bad_fd = mkstemp(bad_path);
    assert(bad_fd >= 0);
    assert(write(bad_fd, invalid_contents, sizeof(invalid_contents) - 1u) ==
           (ssize_t)(sizeof(invalid_contents) - 1u));
    assert(fchmod(bad_fd, 0700) == 0);
    assert(close(bad_fd) == 0);
    bad_args[0] = bad_path;
    bad_args[1] = NULL;
    assert(ha_process_start(&supervisor, bad_path, bad_args, &process) == HA_ERR_IO);
    assert(unlink(bad_path) == 0);
  }
  {
    int inherited[2];
    int inherited_fd;
    char *envp[] = {"CORA_TEST=ok", "PATH=/usr/bin:/bin", NULL};
    char *args[] = {
      "/bin/sh",
      "-c",
      "read line <&3 && test \"$CORA_TEST\" = ok && test \"$line\" = inherited",
      "native-options-test",
      NULL
    };
    ha_process_start_options_t options;
    memset(&options, 0, sizeof(options));
    options.struct_size = (uint32_t)sizeof(options);
    options.environment = envp;
    options.working_directory = "/tmp";
    assert(pipe(inherited) == 0);
    assert(write(inherited[1], "inherited\n", 10u) == 10);
    assert(close(inherited[1]) == 0);
    inherited_fd = inherited[0];
    if (inherited_fd != 3) {
      assert(dup2(inherited_fd, 3) == 3);
      assert(close(inherited_fd) == 0);
      inherited_fd = 3;
    }
    options.inherited_fds = &inherited_fd;
    options.inherited_fd_count = 1u;
    assert(ha_process_start_ex(&supervisor, "/bin/sh", args,
                               &options, &process) == HA_OK);
    for (unsigned i = 0u; i < 50u; ++i) {
      assert(ha_process_supervisor_poll(&supervisor, 200u + (uint64_t)i,
                                        &reaped) == HA_OK);
      if (reaped != 0u) break;
      { struct timespec delay = {0, 10000000L}; (void)nanosleep(&delay, NULL); }
    }
    assert(ha_process_get_status(&supervisor, process, &state,
                                 &exit_code, &term_signal) == HA_OK);
    assert(state == HA_PROCESS_EXITED);
    assert(exit_code == 0);
    assert(ha_process_release(&supervisor, process) == HA_OK);
    assert(close(inherited_fd) == 0);
  }
  puts("Linux process supervisor tests passed");
  return 0;
}
