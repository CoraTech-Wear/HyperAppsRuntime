# Cora Platform — Baseline Audit (Stage 0)

- **Date:** 2027-01-01
- **Repository:** `CoraTech-Wear/HyperAppsRuntime`
- **Branch:** `fix/embedded-linux-compat`
- **HEAD:** `79b12e96e2466d1f6905bb5b46bae2bfc595243f` ("docs: define daemon-owned broker integration plan")
- **Baseline:** `main` at `76ca3d1a433af10587f2e4adef99c67769ea6484`
- **PR:** [#33](https://github.com/CoraTech-Wear/HyperAppsRuntime/pull/33) — open, `mergeable_state=clean`, 130 commits, +2844 / −92, 38 files
- **Scope of this audit:** discover what the branch actually implements today before Stage 1 work. Every finding below cites a file:line or a CI run.

---

## 1. Git and CI state

### 1.1 Branch state

`git log main..HEAD --oneline | wc -l` → **130** commits. Recent 19 commits on top of the previously audited `8dff35c`:

| Area | Commits (short SHA) |
|---|---|
| Router length-safe compare | `9e2654d`, `f8ce5c1` |
| Atomic CLOEXEC for socket/accept/recvmsg | `0d7df45`, `e5cc184`, `856b849`, `307eafc`, `c77daf1`, `a96f25a`, `2fbb0eb`, `997626b` |
| secure_random atomic open / close handling | `9335299`, `f652594`, `9e75424` |
| Process supervisor exec error pipe | `e30945c`, `ad61d71` |
| Adopted broker channel requires CLOEXEC | `8c746ab`, `a8b8bf8`, `5918a48`, `2336eb7` |
| Daemon-broker integration design doc | `79b12e9` |

### 1.2 CI at current HEAD

GitHub Actions run **`53097450416`** (`pull_request`, completed **success**, head SHA `79b12e9...`):

| Job | Result | Key steps |
|---|---|---|
| `Core / gcc` | success | Configure, Build, Test, Verify minimal configuration — all success |
| `Core / clang` | success | Configure, Build, Test — all success (minimal config skipped by matrix) |
| `ARMv7 EABI5 hard-float cross-build` | success | Core build, Daemon build, ELF ABI/loader verify — all success |

- CI is a `ubuntu-latest` runner with **glibc host headers**; the ARMv7 job uses `gcc-arm-linux-gnueabihf` with its default sysroot. That is an ABI check only, **not** X5 glibc 2.23 sysroot validation, **not** uClibc, **not** AArch64.
- No Clang/ARMv7/uClibc device runtime evidence exists. Everything target-side is `NOT DEVICE VERIFIED`.

### 1.3 Local verification performed for this audit

| Check | Result |
|---|---|
| GCC 14.2 host compile of all `src/**/*.c` + `src/daemon/main.c` with `-std=c11 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes -Wmissing-prototypes` | pass, 0 warnings |
| 24 unit tests linked against the compiled core | 24/24 pass |
| ASan + UBSan rebuild of core and all 24 unit tests | 24/24 pass, no reports |
| CMake / Clang local build | **not run** — `cmake` and `clang` are not installed in this sandbox and package install failed; CI job results are the evidence for those |
| ARMv7/AArch64 cross-compile locally | **not run** — no cross toolchain in sandbox; CI ARMv7 job is the evidence |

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

All six claims are true as of `79b12e9`. Nothing in this audit relies on the historical CI runs mentioned in the roadmap; run `53097450416` is the current one.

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
| `ha_broker_linux_*` | broker thread | listener and accepted control fd owned by caller; one received channel fd on success; all received fds closed on failure | `close_received_fds()` |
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
| Module ABI value codec / envelope / HAIP adapter / router registry / pending table | implemented (unit-tested) | `src/ipc/module_*.c`, 6 test files |
| Module Router dispatch integration + pending wiring | **missing** | no callers; docs state "daemon dispatch integration pending" (`MODULE-HAIP-MAPPING-v0.1.md:3`) |
| `ha_module_client_api_v1_t` implementation (`ha_module_get_client_api_v1`) | **missing** | header only (`module_abi.h:104-131`) |
| HyperUI / Renderer / HyperVM / WAMR adapter / HAR packaging | **missing** | architecture docs only |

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
Files:
- docs/audit/BASELINE-AUDIT.md
Tests:
- Host gcc manual build of src/**/*.c + src/daemon/main.c (C11, -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes -Wmissing-prototypes): PASS (0 warnings)
- 24 unit tests linked against core: 24/24 PASS
- ASan+UBSan rebuild, 24 unit tests: 24/24 PASS
- No test code changed in this stage
Build matrix:
- Host GCC: PASS (manual, this sandbox)
- Host Clang: NOT RUN locally (no clang); CI run 53097450416 job "Core / clang" SUCCESS
- ARMv7: NOT RUN locally (no toolchain); CI job "ARMv7 EABI5 hard-float cross-build" SUCCESS (ABI-only, glibc host sysroot)
- AArch64: NOT RUN — no toolchain, no CI job
- uClibc compatibility: NOT VERIFIED — no toolchain, no CI job
Security review:
- Verified roadmap §3.1–3.6 fixes are present at HEAD 79b12e9
- Confirmed no daemon wiring for broker/supervisor/launch registry/module stack; daemon remains fail-closed (empty registry)
- Confirmed launch_registry_match irreversible consume, no per-slot close API, PID-only exit callback, blocking poll loop remain as gaps for Stages 3–6
Known limitations:
- CMake not available in sandbox; build config was verified by reading + CI, not by running cmake locally
- CI evidence is remote glibc-on-x86_64 + ARMv7 ABI check only
Device verification:
- NOT DEVICE VERIFIED (all targets)
Commit:
- <this commit>
Next stage:
- Stage 1: Trusted App Registry Loader
```
