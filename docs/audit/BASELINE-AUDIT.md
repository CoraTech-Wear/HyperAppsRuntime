# Cora Platform — Baseline Audit (Stage 0)

- **Date:** 2027-01-01
- **Repository:** `CoraTech-Wear/HyperAppsRuntime`
- **Branch:** `fix/embedded-linux-compat`
- **HEAD (audited acceptance revision):** `b5d83ac4b0406f811c317520e702d09f5d43ca4a` ("docs(audit): update stage 0 audit to acceptance head and module inventory")
- **Code baseline audited:** `79b12e96e2466d1f6905bb5b46bae2bfc595243f` ("docs: define daemon-owned broker integration plan"). Since that baseline: `1e97374`/`fdb81f5` touch docs only; `d555f35` fixes two test fixtures; `b5d83ac` updates this audit.
- **Baseline:** `main` at `76ca3d1a433af10587f2e4adef99c67769ea6484`
- **PR:** [#33](https://github.com/CoraTech-Wear/HyperAppsRuntime/pull/33) — open, `mergeable_state=clean`, 134 commits, 40 files, +3183 / −94 (as of `b5d83ac`)
- **Scope of this audit:** discover what the branch actually implements today before Stage 1 work. Every finding below cites a file:line or a CI run.

---

## 1. Git and CI state

### 1.1 Branch state

`git log main..HEAD --oneline | wc -l` → **134** commits (as of `b5d83ac`). Recent 19 code/doc commits on top of the previously audited `8dff35c`, followed by the Stage 0 audit commits `1e97374`, `fdb81f5`, `d555f35` (test fixes) and `b5d83ac`:

| Area | Commits (short SHA) |
|---|---|
| Router length-safe compare | `9e2654d`, `f8ce5c1` |
| Atomic CLOEXEC for socket/accept/recvmsg | `0d7df45`, `e5cc184`, `856b849`, `307eafc`, `c77daf1`, `a96f25a`, `2fbb0eb`, `997626b` |
| secure_random atomic open / close handling | `9335299`, `f652594`, `9e75424` |
| Process supervisor exec error pipe | `e30945c`, `ad61d71` |
| Adopted broker channel requires CLOEXEC | `8c746ab`, `a8b8bf8`, `5918a48`, `2336eb7` |
| Daemon-broker integration design doc | `79b12e9` |

### 1.2 CI at current HEAD

Latest GitHub Actions run for the audited revision: **`53123548772`** (`pull_request`, completed **success**, head SHA `b5d83ac4b0406f811c317520e702d09f5d43ca4a`, <https://github.com/CoraTech-Wear/HyperAppsRuntime/actions/runs/53123548772>):

| Job | Result | timestamps (UTC) | Key steps |
|---|---|---|---|
| `Core / gcc` | success | 10:08:22 → 10:08:37 | Configure, Build, Test, Verify minimal configuration |
| `Core / clang` | success | 10:08:22 → 10:08:40 | Configure, Build, Test |
| `ARMv7 EABI5 hard-float cross-build` | success | 10:08:42 → 10:09:32 | Core build, Daemon build, ELF ABI/loader verify |

- Job conclusions above were read from the GitHub Actions API (`/actions/runs/53123548772/jobs`) on 2027-01-01.
- Earlier runs `53097450416` (`79b12e9`), `53117176510` (`1e97374`) and `53117884911` (`fdb81f5`) also passed; `53123548772` covers the acceptance test fixes and audit update and re-confirms all three jobs.
- CI is a `ubuntu-latest` runner with **glibc host headers**; the ARMv7 job uses `gcc-arm-linux-gnueabihf` with its default sysroot. That is an ABI check only, **not** X5 glibc 2.23 sysroot validation, **not** uClibc, **not** AArch64.
- No Clang/ARMv7/uClibc device runtime evidence exists. Everything target-side is `NOT DEVICE VERIFIED`.

### 1.3 Local verification (executor report)

> **Provenance:** the three host checks below are **executor-reported** results produced inside the audit sandbox (GCC 14.2, Debian x86_64). They have not been independently reproduced by a reviewer. Exact commands and the captured summary lines are included so they can be re-run. Anything not run here is explicitly marked **NOT RUN**.

Environment: `gcc (Debian 14.2.0-19) 14.2.0`, x86_64 Linux; `cmake` and `clang` are not installed and package download failed, so CMake/Clang builds were **not run** locally (CI is the only Clang evidence).

**1) Host GCC compile (25 source files: 24 Core/platform sources + `src/daemon/main.c`)**

```sh
cd /root/userdata/workspace/HyperAppsRuntime   # repo root in audit sandbox; audited revision b5d83ac4b0406f811c317520e702d09f5d43ca4a
mkdir -p /tmp/stage0-results/obj
for f in src/core/*.c src/ipc/*.c src/service/*.c src/client/*.c src/kits/*.c \
         src/platform/linux/*.c src/daemon/main.c; do
  gcc -std=c11 -DHA_ENABLE_UNIX_SOCKET=1 -DHA_ENABLE_PROCESS_MANAGER=1 \
      -DHA_ENABLE_IPC=1 -Iinclude \
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes \
      -Wmissing-prototypes -c -o "/tmp/stage0-results/obj/$(basename "$f" .c).o" "$f"
done
ar rcs /tmp/stage0-results/libcore.a /tmp/stage0-results/obj/*.o
```

Captured summary: `gcc_build=PASS objects=25` (0 warnings; 25 `.o` files, including `main.o`).

**2) 24 unit tests linked against that core library**

```sh
pass=0; fail=0
for t in tests/unit/test_*.c; do
  n=$(basename "$t" .c)
  gcc -std=c11 -Iinclude -o "/tmp/stage0-results/$n" "$t" /tmp/stage0-results/libcore.a
  if "/tmp/stage0-results/$n" >"/tmp/stage0-results/$n.out" 2>&1; then pass=$((pass+1)); else fail=$((fail+1)); fi
done
echo "unit_tests_pass=$pass unit_tests_fail=$fail"
```

Captured summary: `unit_tests_pass=24 unit_tests_fail=0`.

**3) ASan + UBSan rebuild and re-run with `-fno-sanitize-recover=all` (24 Core/platform sources, all 24 unit tests)**

```sh
mkdir -p /tmp/acceptance-asan/obj
for f in src/core/*.c src/ipc/*.c src/service/*.c src/client/*.c src/kits/*.c \
         src/platform/linux/*.c; do
  gcc -std=c11 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
      -fno-omit-frame-pointer -DHA_ENABLE_UNIX_SOCKET=1 \
      -DHA_ENABLE_PROCESS_MANAGER=1 -Iinclude \
      -c -o "/tmp/acceptance-asan/obj/$(basename "$f" .c).o" "$f"
done
ar rcs /tmp/acceptance-asan/libcore.a /tmp/acceptance-asan/obj/*.o
pass=0; fail=0
for t in tests/unit/test_*.c; do
  n=$(basename "$t" .c)
  gcc -std=c11 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
      -Iinclude -o "/tmp/acceptance-asan/$n" "$t" /tmp/acceptance-asan/libcore.a
  if "/tmp/acceptance-asan/$n" >"/tmp/acceptance-asan/$n.out" 2>&1; then
    pass=$((pass+1))
  else
    fail=$((fail+1)); echo "FAIL $n"; tail -5 "/tmp/acceptance-asan/$n.out"
  fi
done
echo "asan_ubsan_norecover_pass=$pass asan_ubsan_norecover_fail=$fail"
echo "sanitizer_reports=$(grep -l -E 'AddressSanitizer|runtime error:|LeakSanitizer' /tmp/acceptance-asan/*.out 2>/dev/null | wc -l)"
```

Captured summary (after the acceptance test fixes below):

```text
asan_ubsan_norecover_pass=24 asan_ubsan_norecover_fail=0
sanitizer_reports=0
```

Acceptance history / fixes made while producing this result:

- A first default-recovery ASan+UBSan run exposed a test-fixture out-of-bounds write: `tests/unit/test_app_registry.c:37:23: runtime error: index 65 out of bounds for type 'char [65]'`. `package_digest` is 65 bytes; the test wrote `[65]`. Fixed by filling the 65-byte field with hex digits (`memset(..., '0', sizeof(...))`) to represent an over-long/unterminated digest with no write past index 64. (Previously recorded as R-13, now **fixed**.)
- Under `-fno-sanitize-recover=all`, `tests/unit/test_haip_unix_server.c` failed its `filler_count > 0` assertion in the descriptor-exhaustion case when the sanitizer runtime left no free descriptor holes below `max_open_fd`. The test now treats "already at limit with no holes" as a valid precondition, still requires `accept` to return `HA_ERR_LIMIT`, and raises the limit by one descriptor (instead of closing a filler) before checking the next successful accept.

| Check | Result | Evidence type |
|---|---|---|
| Host GCC compile of 25 sources (flags above) | PASS, 0 warnings, 25 objects | 执行者报告（命令与输出摘要见上） |
| 24 unit tests against compiled core | 24/24 PASS | 执行者报告（命令与输出摘要见上） |
| ASan + UBSan (`-fno-sanitize-recover=all`), 24 unit tests | 24/24 exit 0; 0 sanitizer reports (`sanitizer_reports=0`) | 执行者报告（命令与输出摘要见上；已复核全部 `.out` 文件） |
| CMake / Clang local build | **NOT RUN** — tools absent, install failed | 不适用；CI job 结果见 §1.2 |
| ARMv7/AArch64 cross-compile locally | **NOT RUN** — no cross toolchain in sandbox | 不适用；ARMv7 由 CI 验证，AArch64 无 CI |

---

## 2. Verification of roadmap §3 claims

| § | Claim | Evidence | Verdict |
|---|---|---|---|
| 3.1 | Router compares length-delimited identifiers without `strcmp`, clears `out_route` on failure, has tests | `src/ipc/module_router.c:20-25` (`identifier_matches` via `memcmp`), `:102` (`memset(out_route, ...)` at entry), `:115-118`; test `tests/unit/test_module_router.c:62-82` (malloc'd 4-byte non-NUL identifier, asserts `HA_ERR_NOT_FOUND` and zeroed output) | **confirmed** |
| 3.2 | Atomic CLOEXEC via `SOCK_CLOEXEC`, `accept4`, `MSG_CMSG_CLOEXEC`, `pipe2(O_CLOEXEC)`; no racy fallback | `src/platform/linux/haip_unix_server.c:52, 106-111`; `src/platform/linux/launch_broker_linux.c:41, 124-129`; `:194`; `src/platform/linux/process_supervisor.c:74-75`; `src/platform/linux/secure_random.c:29`; tests: `test_haip_unix_server.c:49,70,72`, `test_launch_broker_linux.c:130-133` | **confirmed** |
| 3.3 | secure_random: successful read preserved on close error; no close retry; atomic `O_CLOEXEC`; no fcntl fallback | `src/platform/linux/secure_random.c:21-30` (compile-time `#error` if `O_CLOEXEC` unavailable), `:40-49` (`(void)close(fd); return HA_OK;`) | **confirmed** |
| 3.4 | Process supervisor exec-error pipe handles EINTR/partial read/write; EOF-zero = success; failure tests added | `src/platform/linux/process_supervisor.c:84-110` (child write loop, parent read loop, `n < 0 \|\| child_errno_offset != 0` → failure); test `tests/unit/test_process_supervisor.c:58-80` (invalid executable file → `HA_ERR_IO`) | **confirmed** |
| 3.5 | `adopt_broker_channel` rejects non-CLOEXEC descriptor, still sets `O_NONBLOCK`, ownership only on `HA_OK` | `src/platform/linux/haip_connection_manager.c:195-213`; header `include/hyperapps/haip_connection_manager.h:88-97`; test `test_haip_connection_manager.c:163-176` | **confirmed** |
| 3.6 | `docs/architecture/DAEMON-BROKER-INTEGRATION-v0.1.md` exists with the listed gap analysis | file present, HEAD commit `79b12e9`; sections §2/§7/§8/§11 match code state | **confirmed** |

All six claims are true as of code baseline `79b12e9`; later commits touch only `docs/audit/BASELINE-AUDIT.md` and two test fixtures (`d555f35`). Nothing in this audit relies on the historical CI runs mentioned in the roadmap; GitHub Actions run `53123548772` (on `b5d83ac`) is the current one.

---

## 3. Current module wiring (dependency graph)

```
                        src/daemon/main.c
                              │
      ┌───────────────────────┼────────────────────────────┬─────────────────────┐
      ▼                       ▼                            ▼                     ▼
ha_runtime_t           haip_unix_server            haip_connection_manager   ha_service_router
(core/runtime.c)       (platform/linux)             (platform/linux)          (service/router.c)
                              │                            │                     │
                              └──────────┐        ┌────────┴──────────┐          ├── ha_service_manager (service/service.c)
                                         ▼        ▼                   ▼          └── ha_service_policy (service/policy.c)
                                  haip_unix.c  haip_session.c    haip_unix_rx/tx
                                                   │
                                              haip_message.c
                              │
                              ▼
                     ha_app_registry (empty at startup)
                     (core/app_registry.c)

  NOT WIRED (compiled into Core, zero callers in src/ except tests):
   ├── launch_broker_linux.c  ──► broker_control.c
   ├── core/launch_registry.c (depends on broker_control.h)
   ├── platform/linux/process_supervisor.c
   ├── ipc/module_router.c    ──► module_abi.c
   ├── ipc/module_pending.c   ──► module_router.h
   ├── ipc/module_envelope.c
   ├── ipc/module_codec.c
   └── ipc/module_haip_adapter.c ──► haip_message.c

  NOT IMPLEMENTED AT ALL:
   HyperUI, HyperVM/WAMR adapter, HAR package/manifest, installer,
   registry loader, Broker executable, launch lifecycle manager.
```

Evidence for "not wired": `grep -rn` over `src/` finds no calls to `ha_broker_linux_*`, `ha_launch_registry_*`, `ha_process_*`, `ha_module_router_*`, `ha_module_pending_*`, or `haip_connection_manager_adopt_broker_channel` outside their own implementation files and tests.

---

## 4. Thread / FD ownership / lifecycle baseline

All runtime state is single-owner-thread today: the daemon calls `haip_connection_manager_poll_once()` from `main()`, and every callback executes synchronously on that thread (`src/daemon/main.c:374-389`; `include/hyperapps/haip_connection_manager.h:67-70`). Signal handler only sets `g_stop_requested` (`main.c:57-60`).

| Component | Owner | FD ownership rule | Close / cleanup path |
|---|---|---|---|
| `haip_unix_server_t` | daemon thread | owns listener fd; path inode tracked to unlink only if unchanged | `haip_unix_server_close()` (`haip_unix_server.c:122-140`) |
| `haip_unix_server_accept()` | daemon thread | transfers one accepted fd to caller; `accept4` sets CLOEXEC+NONBLOCK atomically | caller closes |
| `haip_connection_manager_t` | daemon thread | owns accepted/adopted slot fds; per-slot close is static/internal | `haip_manager_close_slot()` (static, `haip_connection_manager.c:27-39`), public `close_all()` only |
| `haip_connection_manager_adopt_broker_channel()` | daemon thread | ownership transfers only on `HA_OK`; rejects non-CLOEXEC | caller must close on failure |
| `ha_broker_linux_*` | caller thread only — **Broker is not integrated yet; no dedicated Broker thread or process exists in this repository** | listener and accepted control fd owned by caller; one received channel fd on success; all received fds closed on failure | `close_received_fds()` |
| `ha_process_supervisor_t` | owner thread | child pid owned by supervisor slot; exec-error pipe internal | `ha_process_supervisor_poll()` reaps; `ha_process_release()` frees slot |
| `ha_launch_registry_t` | owner thread | no fds | `revoke_pid` / `revoke_epoch` |
| `ha_app_registry_t` | owner thread | no fds; in-memory records | none (no unregister API) |
| `ha_module_pending_t` | owner thread (documented) | no fds; holds callbacks/user_data | `finish()` clears entry before callback |

Gaps in this ownership model that block Broker integration:

1. Connection manager exposes **no single-slot close** and **no slot-close/EOF notification** to the daemon. `haip_manager_close_slot()` is static (`haip_connection_manager.c:27`), header only declares `close_all` (`haip_connection_manager.h:113`). A slot can die on EOF/protocol error/POLLHUP inside `poll_once` (`haip_connection_manager.c:276-306`) without daemon knowing.
2. Slot struct carries only `fd`, peer creds, `trusted_app_id`, session, rx/tx — **no launch nonce, epoch, pid, or slot-to-launch reference** (`haip_connection_manager.h:19-31`).
3. Process supervisor exit callback is `void (*)(pid_t, void *)` — PID only (`process_supervisor.h:34`), which is insufficient to pick the exact launch instance under PID reuse (documented in `DAEMON-BROKER-INTEGRATION-v0.1.md` §7).
4. Daemon event loop is one blocking `poll_once(&connections, 250)` (`main.c:375`); Broker control fd, supervisor wakeups and service timers are not in the same poll set.
5. `ha_launch_registry_match()` sets `channel_registered = 1` before returning and returns `HA_ERR_PERMISSION` on any second attempt (`launch_registry.c:78-81`). A failed slot adoption after a successful match consumes the launch permanently — there is no rollback.
6. App registry is created empty and there is no loader: `main.c:343-346`; startup message `main.c:371`; no file parsing code anywhere in `src/core/app_registry.c` (only init/register/set_enabled/resolve_peer/find).

---

## 5. Implemented / partial / missing inventory

| Capability | Status | Evidence |
|---|---|---|
| HAIP framing/message/JSON session | implemented | `src/ipc/haip_message.c`, `haip_session.c`, `platform/linux/haip_unix.c` |
| Unix listener (owner-only socket, inode-safe unlink) | implemented | `haip_unix_server.c:74-102` |
| Connection manager poll / send / adopt / close_all | implemented | `haip_connection_manager.c` |
| Connection manager per-slot close + close event | **missing** | header has no API |
| App registry in-memory record + uid/gid resolve | implemented | `src/core/app_registry.c` |
| App registry trusted loader / on-disk format | **missing** | no parser/loader in repo |
| Broker control listener + peer-cred accept | implemented (primitive) | `launch_broker_linux.c:30-145` |
| Broker registration receive + 95-byte decode | implemented (primitive) | `launch_broker_linux.c:148-243`, `broker_control.c:22-64` |
| Broker executable / daemon broker state machine / epoch | **missing** | no caller; integration doc only |
| Launch registry record/match/revoke | implemented; match not two-phase | `launch_registry.c:34-110` |
| Process supervisor start/stop/reap/release | implemented | `process_supervisor.c` |
| Process supervisor exit info beyond PID | **missing** | callback signature |
| Launch lifecycle manager (ties registry+broker+supervisor+HAIP) | **missing** | no code |
| Unified daemon event loop | **missing** | `main.c:374-389` |
| Module ABI v1 — local types + `ha_module_value_validate` / `ha_module_call_validate` (identifiers, UTF-8, payload bounds) | implemented as standalone component; unit-tested | `include/hyperapps/module_abi.h`, `src/ipc/module_abi.c`, `tests/unit/test_module_abi.c` |
| Module ABI value codec v1 (big-endian typed value list) | implemented as standalone component; unit-tested | `module_codec.h/.c`, `tests/unit/test_module_codec.c` |
| Module Message Envelope v1 (24-byte header, kind/flags/status/request-id checks) | implemented as standalone component; unit-tested | `module_envelope.h/.c`, `tests/unit/test_module_envelope.c` |
| Module Router (route register/unregister, version resolve, authorization callback, ambiguity rejection, length-safe compare) | implemented as standalone component; unit-tested — **no call dispatch / response routing / daemon integration** | `module_router.h/.c`, `tests/unit/test_module_router.c`; doc status `MODULE-HAIP-MAPPING-v0.1.md:3` ("daemon dispatch integration pending") |
| Module Pending (correlation table: allocate/add/complete/cancel/expire/caller_stopped/provider_stopped) | implemented as standalone component; unit-tested — **no dispatcher/daemon integration** | `module_pending.h/.c`, `tests/unit/test_module_pending.c` |
| Module HAIP Adapter (Envelope↔HAIP JSON + strict Base64, metadata/request-id consistency) | implemented as standalone component; unit-tested — **no dispatcher/daemon integration** | `module_haip_adapter.h/.c`, `tests/unit/test_module_haip_adapter.c` |
| Module dispatcher (integrate router resolve + pending add + HAIP send + response/cancel/event forwarding) | **missing** | no callers of router/pending/adapter in `src/daemon/` or elsewhere; docs state pending integration |
| `ha_module_client_api_v1_t` implementation (`ha_module_get_client_api_v1`) | **missing** | header only (`module_abi.h:104-131`) |
| HyperUI / Renderer / HyperVM / WAMR adapter / HAR packaging | **missing** | architecture docs only |

### 5.1 Module stack acceptance re-check (Pending + HAIP Adapter)

**Scope:** `src/ipc/module_pending.c`, `src/ipc/module_haip_adapter.c` re-read at HEAD `fdb81f5`; no production code change was required by this re-check.

- **Pending lifecycle:** entry is cleared (`memset`) before `cancel_dispatch` or caller completion callback runs (`module_pending.c:49-72`, `:181-187`), so cancel/complete/expire re-entry sees `NOT_FOUND` instead of a second callback. `complete()` requires matching provider session; `cancel()` keys on caller session + original request ID; `caller_stopped()` clears without invoking the dead caller callback while still cancelling provider work; `provider_stopped()` matches exact provider app ID + session and completes with `HA_ERR_DISCONNECTED`; `expire()` uses `deadline_monotonic_ms <= now_ms` and skips 0 deadlines. Request IDs: `allocate_id()` returns nonzero, skips all active entries, and wraps `UINT64_MAX → 1` (`:91-118`); `add()` rejects duplicate runtime IDs and duplicate caller `(session, request_id)` (`:133-145`).
- **Pending residual gaps (not fixed in this round):** no launch/epoch binding yet (Stage 7); owner-thread-only rule is documentation-only; `validate_result()` does not bound the aggregate value payload (ABI-05 from first review); allocate→add is a two-step, non-reserving API.
- **HAIP Adapter:** `b64_decode_json()` rejects bad alphabet, misaligned length, misplaced/one-sided padding, and non-canonical trailing bits (`:41-79`); capacity is checked before every output byte (`:66-75`); encode validates the envelope and kind/interface/method shape (`:102-114`); decode requires matching kind↔HAIP type and exact request ID (`:149-152`), rejects zero session/request IDs, and rejects routing metadata on RESPONSE/CANCEL (`:153-163`); Base64 expansion + metadata still must fit the HAIP frame limit (enforced by `haip_message_encode`).
- **HAIP Adapter residual gaps (not fixed in this round):** unit tests cover only one malformed Base64 case; no fuzz/negative tests for non-canonical trailing bits, embedded whitespace, or `data_json_size` mismatch (Stage 8).
- **Newly added/fixed tests in this round:** `tests/unit/test_app_registry.c:37` fixture overflow fixed; `tests/unit/test_haip_unix_server.c` descriptor-exhaustion setup made sanitizer-runtime independent. No new tests were added for module_pending/module_haip_adapter yet.

---

## 6. Risk register (ordered by roadmap priority)

| ID | Risk | Evidence | Blocks | Stage |
|---|---|---|---|---|
| R-01 | Daemon cannot authenticate any app: registry is empty and there is no trusted loader. Fail-closed today, but no path to become useful. | `main.c:343-346,371`; no loader in `app_registry.c` | Stage 1 | 1 |
| R-02 | Broker identity is only a caller-supplied UID/GID pair; no daemon configuration source, no broker executable, no enable/disable state machine. Deploying with same UID cannot be trusted. | `launch_broker_linux.c:120,174`; no config in daemon | Stage 2 | 2 |
| R-03 | `ha_launch_registry_match()` consumes the launch irreversibly before slot adoption; adoption failure leaves a launch that can never register. | `launch_registry.c:78-81` | Stage 3 | 3 |
| R-04 | No per-slot close API and no close notification; daemon cannot revoke a channel or detect EOF. | `haip_connection_manager.h` API list; `haip_connection_manager.c:27-39,276-306` | Stage 4 | 4 |
| R-05 | No launch lifecycle manager; supervisor exit callback is PID-only; broker disconnect cannot revoke epoch-scoped slots. | `process_supervisor.h:34`; no launch manager | Stages 5, 7 | 5 |
| R-06 | Daemon blocks in `poll_once(...,250)`. Adding another blocking poll would create latency/starvation; shutdown/reactivation timing not unified. | `main.c:374-389` | Stage 6 | 6 |
| R-07 | Module pending table is not bound to a launch/epoch and has no dispatcher caller; late responses from a previous launch cannot be distinguished because no launch identity flows into pending. | `module_pending.c` (no epoch field); no callers | Stage 7 | 7 |
| R-08 | No end-to-end tests for registry load → broker → launch → channel → exit → cleanup; existing tests are unit-level only (plus daemon lifecycle smoke test). | `tests/` listing; `tests/integration/test_daemon.c` only tests start/lock/shutdown | Stage 8 | 8 |
| R-09 | Target compatibility unproven: `syscall(SYS_accept4/SYS_pipe2)`, `MSG_CMSG_CLOEXEC`, `SOCK_CLOEXEC`, `O_CLOEXEC` need uClibc/glibc-2.23-2.27 header & kernel verification; no AArch64 or uClibc CI job. If `SYS_*` undefined the code compiles to a runtime `ENOSYS` failure (fail-closed but unavailable with no specific status). | `haip_unix_server.c:106-111`, `launch_broker_linux.c:124-129`, `process_supervisor.c:74-75`, `secure_random.c:21`; `.github/workflows/ci.yml` | Stage 9 | 9 |
| R-10 | Documentation/API drift: `APP-PLATFORM-ARCH-v0.2` describes router correlation/routing as if implemented; Module client ABI has no implementation; README "current implementation status" needs re-check after this branch. | `APP-PLATFORM-ARCH-v0.2.md` §3 vs `module_router.c`; `module_abi.h:104-131` | Stage 10 | 10 |
| R-11 | Broker control receive logic keeps `set_fd_flags()` (validates CLOEXEC, sets O_NONBLOCK) on fds already set by `accept4`/`recvmsg`; this is read-modify-write of O_NONBLOCK only, and fails closed if CLOEXEC missing — no race, but redundant calls; ensure future refusal stays as-is. | `launch_broker_linux.c:63-73,132,219` | none (informational) | — |
| R-12 | `haip_connection_manager_adopt_broker_channel()` sets `O_NONBLOCK` via `fcntl` after verifying CLOEXEC. Only O_NONBLOCK is mutable; acceptable now, but any future need to set CLOEXEC here must be rejected. | `haip_connection_manager.c:203-213` | none (informational) | — |
| R-13 | ~~Test fixture out-of-bounds write found by UBSan: `tests/unit/test_app_registry.c:37` writes `package_digest[65]` on a 65-byte array.~~ **Fixed in this acceptance round** (memset of the 65-byte field; no write past index 64). | diff `tests/unit/test_app_registry.c`; final ASan/UBSan run 0 reports | resolved | — |

---

## 7. Stage execution order (with dependencies)

The roadmap's Stage 0→10 order remains valid. Practical dependency notes to keep each stage reviewable:

1. **Stage 1 (Registry loader)** — standalone, no dependency. Establish schema + strict parser + tests. Daemon integration can remain a later switch.
2. **Stage 2 (Broker identity/state machine)** — needs a deployment configuration source; must fail closed if UID/GID absent or equal to ordinary app; state machine (Disabled/Starting/Ready/Failed/Stopping) can be unit-tested without daemon wiring.
3. **Stage 3 (Launch registry two-phase)** — implement `prepare`/`commit`/`rollback` or validate+commit split; depends only on existing registry.
4. **Stage 4 (Connection manager lifecycle)** — per-slot close + slot lifecycle callback + slot→launch opaque tag (no knowledge of launch internals); independent.
5. **Stage 5 (Launch manager)** — integrates 1–4; requires the supervisor to expose exact launch identity (can add generation/ref or opaque tag to exit callback) and requires event loop hookups from Stage 6 or explicit pump API.
6. **Stage 6 (Unified event loop)** — design poll set that includes broker listener/control, HAIP listener/slots, supervisor reaping timer and shutdown; likely must land before or alongside Stage 5 daemon wiring.
7. **Stage 7 (Pending IPC epoch binding)** — needs Stage 5's launch tuple; adds epoch/launch reference to pending entries and clears on launch end.
8. **Stage 8 (Integration tests)** — can start as soon as 1–4 units exist; full lifecycle suite after 5–7.
9. **Stage 9 (Embedded compat matrix)** — parallelizable; add uClibc/AArch64 jobs and document `SYS_*`/`MSG_CMSG_CLOEXEC` availability; no device claim without hardware.
10. **Stage 10 (Docs/API stabilization)** — after implementation; fix existing doc drift (R-10).

Do not enable Broker mode in the daemon before Stage 1–7 acceptance; the current fail-closed behavior must remain until then.

---

## 8. Stage 0 report

```text
Stage: 0 Baseline Audit
Status: COMPLETE
Changes:
- Added docs/audit/BASELINE-AUDIT.md (verified §3 claims, module graph, FD ownership, risk list, stage order)
- Acceptance correction: doc updated to HEAD fdb81f5 / run 53117884911; module stack rows separated into standalone components vs missing daemon integration; Pending + HAIP Adapter re-check recorded (§5.1); fixed test fixture OOB; sanitizer suite re-run with -fno-sanitize-recover=all
Files:
- docs/audit/BASELINE-AUDIT.md
- tests/unit/test_app_registry.c
- tests/unit/test_haip_unix_server.c
Tests (executor report; commands and captured summary lines in §1.3):
- Host gcc compile of 25 sources (src/core, src/ipc, src/service, src/client, src/kits, src/platform/linux + src/daemon/main.c), C11 with -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes -Wmissing-prototypes: PASS (0 warnings, 25 objects)
- 24 unit tests linked against core: 24/24 PASS
- ASan+UBSan with -fno-sanitize-recover=all, 24 unit tests: 24/24 PASS, 0 sanitizer reports (after fixing tests/unit/test_app_registry.c:37 and sanitizer-robust descriptor setup in test_haip_unix_server.c)
- No production library code changed in this stage; only test fixtures
Build matrix:
- Host GCC: PASS (executor report, this sandbox; reproducible commands in §1.3)
- Host Clang: NOT RUN locally (no clang); CI run 53123548772 job "Core / clang" SUCCESS
- ARMv7: NOT RUN locally (no toolchain); CI job "ARMv7 EABI5 hard-float cross-build" SUCCESS (ABI-only, glibc host sysroot)
- AArch64: NOT RUN — no toolchain, no CI job
- uClibc compatibility: NOT VERIFIED — no toolchain, no CI job
Security review:
- Verified roadmap §3.1–3.6 fixes are present at code baseline 79b12e9 (later commits are audit doc + test fixture fixes)
- Confirmed no daemon wiring for broker/supervisor/launch registry/module stack; daemon remains fail-closed (empty registry)
- Confirmed launch_registry_match irreversible consume, no per-slot close API, PID-only exit callback, blocking poll loop remain as gaps for Stages 3–6
Known limitations:
- CMake not available in sandbox; build config was verified by reading + CI, not by running cmake locally
- CI evidence is remote glibc-on-x86_64 + ARMv7 ABI check only
Device verification:
- NOT DEVICE VERIFIED (all targets)
Commit:
- 1e97374, fdb81f5, d555f35 (test fixes), b5d83ac (audit update)

Next stage:
- Stage 1: Trusted App Registry Loader
```
