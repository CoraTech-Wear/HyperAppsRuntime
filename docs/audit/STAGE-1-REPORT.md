# Stage 1 Report — Trusted App Registry Loader

- **Date:** 2027-01-01
- **Branch:** `fix/embedded-linux-compat`
- **Starting HEAD:** `3485a4fc4f61f3f3ce2e47804c6468a015f18180`

## 1. Current state before this stage

- `ha_app_registry_t` (`include/hyperapps/app_registry.h`, `src/core/app_registry.c`) is an in-memory, caller-owned table: init/register/set_enabled/resolve_peer/find.
- The daemon initializes an empty registry and never loads records (`src/daemon/main.c:343-346,371`), so it rejects every client (fail-closed).
- No registry file format, no loader, no on-disk ownership/permission checks, no schema validation, no tests.

## 2. Gaps and risks addressed

| Risk | Stage 1 action |
|---|---|
| Registry had no trusted persistent source | Added v1 file format + strict loader |
| No owner/mode/file-type/symlink validation | `open(root, O_DIRECTORY|O_NOFOLLOW)` + `openat(dirfd, ..., O_NOFOLLOW)` + `fstat` owner/mode/type checks |
| Path traversal / arbitrary filenames | `file_name` restricted to one safe component; rejects `/`, `.`, `..` |
| Malformed/oversized input | 64 KiB file cap, 256-byte line cap, bounded field parsers, strict ASCII tokens |
| Duplicate/conflicting declarations | Duplicate `app_id` and duplicate `(app_id, component_id)` rejected (`HA_ERR_BUSY`) |
| Partial trust on parse failure | Loader zeroes registry/records/components/counts on any failure (`initialized == 0`) |
| Partial-write observation | Single dirfd + single file fd, `fstat` size then exact read + extra-byte check, requires `END` counts; installer must write temp + fsync + rename |
| Silent trust of app-supplied data | API requires caller to pass trusted `root_dir`/`file_name`/`trusted_uid`; no env var; no app-supplied path |

## 3. Minimal design / API added

New public header `include/hyperapps/app_registry_loader.h`:

- Format constants: `HA_APP_REGISTRY_FORMAT_VERSION`, `HA_APP_REGISTRY_MAX_FILE_SIZE` (64 KiB), `HA_APP_REGISTRY_MAX_LINE_SIZE` (256), `HA_APP_REGISTRY_MAX_RECORDS` (64), `HA_APP_REGISTRY_MAX_COMPONENTS` (128), `HA_APP_COMPONENT_ID_MAX` (63), `HA_APP_REGISTRY_FILE_NAME_MAX` (127).
- `ha_app_component_t { app_id, component_id }`.
- `ha_app_registry_load_file(root_dir, file_name, trusted_uid, registry, records, record_capacity, components, component_capacity, out_app_count, out_component_count, scratch, scratch_capacity)`.

File format (documented in `docs/architecture/APP-REGISTRY-FORMAT-v0.1.md`):

```text
HAREG 1
APP <app_id> <uid> <gid> <enabled> <package_digest> <manifest_digest>
COMPONENT <app_id> <component_id>
END <app_count> <component_count>
```

Implementation `src/core/app_registry_loader.c`:

- Directory fd opened `O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW`; fstat: dir, owner == trusted_uid, `(mode & 0022) == 0`.
- File opened `openat(dirfd, name, O_RDONLY|O_CLOEXEC|O_NOFOLLOW)`; fstat: regular file, same owner, `(mode & 0022) == 0`, `0 < size <= 64 KiB`, size <= scratch.
- Reads exactly `st_size` bytes from one fd; a following read must return EOF (detects concurrent growth).
- Parses all lines only after full read; strict tokenization (single spaces, printable ASCII, LF only, no blank lines, max 256 bytes/line).
- `APP` validation: id charset/length, canonical decimal uid/gid (no leading zeros, uint32 range), enabled 0/1, 64-hex digests; registers through existing `ha_app_registry_register` (duplicate app ID → `HA_ERR_BUSY`).
- `COMPONENT`: app must already exist; id validation; duplicate `(app_id, component_id)` → `HA_ERR_BUSY`; capacity enforced.
- `END`: counts must match parsed app/component counts and must be the last line.
- Any failure: zero outputs, `registry.initialized = 0`, counts = 0.

## 4. Files

- Added `include/hyperapps/app_registry_loader.h`
- Added `src/core/app_registry_loader.c`
- Added `tests/unit/test_app_registry_loader.c`
- Added `docs/architecture/APP-REGISTRY-FORMAT-v0.1.md`
- Added `docs/audit/STAGE-1-REPORT.md` (this file)
- Updated `CMakeLists.txt` (core source + test registration)
- Updated `README.md` (implementation status)
- Updated `docs/architecture/APP-IDENTITY-AUTH-v0.1.md` (loader boundary note)

## 5. Tests

`tests/unit/test_app_registry_loader.c` covers:

- Valid file with 2 apps / 3 components: fields, digests, enabled flags, component mapping, peer resolution (enabled only).
- Valid empty registry (`HAREG 1` + `END 0 0`).
- Rejects: bad magic, unsupported version, empty file, missing final LF, CRLF, blank line, trailing space, trailing line after `END`, missing `END`, duplicate app ID, duplicate component, component for unknown app, `END` count mismatch, uid overflow, leading-zero uid, enabled=2, 63-char digest, non-hex digest, 64-char app ID, line > 256, record capacity too small, component capacity too small, scratch too small, wrong trusted UID, file mode 0660, dir mode 0770, symlink file, `../x`, `sub/x`, `..`, `.`, empty name, directory as registry file, oversized file (64 KiB + 1).
- Every rejection asserts `registry.initialized == 0`, counts == 0.

Commands (executor report, sandbox GCC 14.2 x86_64):

```text
gcc build (25 core/platform/daemon sources + new loader = 26 objects): PASS, 0 warnings
unit tests: 25/25 PASS
ASan+UBSan (-fno-sanitize-recover=all): 25/25 PASS, sanitizer_reports=0
```

## 6. Build matrix

- Host GCC: PASS (executor report, manual compile)
- Host Clang: NOT RUN locally (no clang); pending CI
- ARMv7: NOT RUN locally (no toolchain); pending CI
- AArch64: NOT RUN
- uClibc compatibility: NOT VERIFIED; loader uses POSIX `open/openat/fstat/read/close` and `O_CLOEXEC/O_NOFOLLOW/O_DIRECTORY` (Linux), target headers still unverified
- Device verification: NOT DEVICE VERIFIED

## 7. Security review

- Loader never trusts app-supplied app_id, path, UID or env var; all trust inputs are function arguments from deployment config.
- Symlink and path traversal are fail-closed; file/dir mode must have no group/other write; owner must equal trusted_uid.
- Fail-closed on partial parse; outputs zeroed and `initialized == 0`.
- Format has no signature/checksum, loader does not verify packages or installer identity; same-UID apps are not isolated by file permissions (documented; Broker model required).
- Daemon is not wired to this loader yet; still rejects all clients.

## 8. Commit / next stage

- Commit: `9c2df58393f1e5b71eccc82888bb9328fa6369c0` — `feat(registry): add trusted app registry file loader` (this metadata line is updated by a docs-only follow-up commit).
- Next stage: Stage 2 — Broker identity and security state machine (unless owner redirects).
