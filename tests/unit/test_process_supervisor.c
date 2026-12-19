#define _POSIX_C_SOURCE 200809L
#include "hyperapps/process_supervisor.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

int main(void) {
  ha_process_supervisor_t supervisor;
  ha_process_slot_t slots[2];
  ha_process_ref_t process;
  ha_process_state_t state;
  int exit_code, term_signal;
  size_t reaped;
  char *args[] = {"/bin/sleep", "30", NULL};

  assert(ha_process_supervisor_init(&supervisor, slots, 2u) == HA_OK);
  assert(ha_process_start(&supervisor, "/bin/sleep", args, &process) == HA_OK);
  assert(ha_process_get_status(&supervisor, process, &state, &exit_code, &term_signal) == HA_OK);
  assert(state == HA_PROCESS_RUNNING);
  assert(ha_process_stop(&supervisor, process, 100u, 1000u) == HA_OK);
  assert(ha_process_stop(&supervisor, process, 101u, 1000u) == HA_OK);
  for (unsigned i = 0u; i < 50u; ++i) {
    assert(ha_process_supervisor_poll(&supervisor, 102u + (uint64_t)i, &reaped) == HA_OK);
    if (reaped != 0u) break;
    { struct timespec delay = {0, 10000000L}; (void)nanosleep(&delay, NULL); }
  }
  assert(ha_process_get_status(&supervisor, process, &state, &exit_code, &term_signal) == HA_OK);
  assert(state == HA_PROCESS_EXITED);
  assert(term_signal != 0 || exit_code >= 0);
  assert(ha_process_release(&supervisor, process) == HA_OK);
  assert(ha_process_get_status(&supervisor, process, &state, &exit_code, &term_signal) == HA_ERR_NOT_FOUND);

  assert(ha_process_start(&supervisor, "/definitely/not/a/program", args, &process) == HA_ERR_PERMISSION);
  puts("Linux process supervisor tests passed");
  return 0;
}
