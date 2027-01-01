# HyperApps App Registry File Format v0.1

**Status:** Implemented loader contract (Stage 1)  
**Loader:** `include/hyperapps/app_registry_loader.h`, `src/core/app_registry_loader.c`  
**Related:** [App Identity and HAIP Authentication v0.1](APP-IDENTITY-AUTH-v0.1.md), [Daemon-Owned Broker Integration Plan v0.1](DAEMON-BROKER-INTEGRATION-v0.1.md)

## 1. Scope

This document defines the installer-owned, on-disk application registry consumed by the Runtime Daemon when it needs a trusted app identity map (app ID, UID/GID, package/manifest digests, enabled state, declared components).

The loader validates the file format, file type, ownership, permissions, size and path confinement. It does **not** verify package signatures or package bytes, does **not** authenticate the installer process, and does **not** decide which directory or UID is trusted. Those are deployment/installer responsibilities outside this loader. The daemon does not call this loader yet (wiring is a later stage).

## 2. File format

The registry is a bounded ASCII text file. Lines are LF-terminated; tokens on a line are separated by exactly one ASCII space; there are no blank lines, no comments, no CR, no tabs and no NUL bytes.

```text
HAREG 1
APP <app_id> <uid> <gid> <enabled> <package_digest> <manifest_digest>
COMPONENT <app_id> <component_id>
END <app_count> <component_count>
```

Rules:

1. `HAREG 1` MUST be the first line. The only supported version is `1` (`HA_ERR_NOT_SUPPORTED` for another version).
2. `APP` lines define applications. Fields:
   - `app_id`: 1..63 characters from `[A-Za-z0-9._-]`, unique in the file.
   - `uid`, `gid`: canonical unsigned 32-bit decimal (`0` or a non-zero-leading digit sequence, max `4294967295`).
   - `enabled`: exactly `0` or `1`.
   - `package_digest`, `manifest_digest`: exactly 64 hexadecimal characters (`[0-9A-Fa-f]`).
3. `COMPONENT` lines declare component identifiers for an application:
   - `app_id` MUST name an `APP` declared earlier in the file.
   - `component_id`: 1..63 characters from `[A-Za-z0-9._-]`.
   - The same `(app_id, component_id)` pair MUST NOT be declared twice (`HA_ERR_BUSY`).
4. `END <app_count> <component_count>` MUST be the final line. Counts use the same canonical decimal rules and MUST equal the number of parsed `APP`/`COMPONENT` lines. Any line after `END` is a format error.
5. A file with no `END` line, a missing final LF, a truncated line, a line longer than 256 bytes (excluding LF), trailing/leading/double spaces, or an unknown record type is rejected as a whole.
6. An explicitly empty registry (`HAREG 1` + `END 0 0`) is valid and is the fail-closed default when no app is enabled.

### Limits

| Limit | Value |
|---|---:|
| Maximum file size | 64 KiB (`HA_APP_REGISTRY_MAX_FILE_SIZE`) |
| Maximum line length (excluding LF) | 256 bytes (`HA_APP_REGISTRY_MAX_LINE_SIZE`) |
| Maximum applications | 64 (`HA_APP_REGISTRY_MAX_RECORDS`) |
| Maximum component entries | 128 (`HA_APP_REGISTRY_MAX_COMPONENTS`) |
| Maximum app/component ID length | 63 characters |
| Digest length | 64 hex characters |

## 3. Trusted location and permissions

The caller supplies `root_dir`, `file_name` and `trusted_uid`; these values MUST come from trusted deployment configuration, never from an application message, application-supplied path or application-writable file.

- `root_dir` MUST be an absolute path to a directory owned by `trusted_uid`, not a symlink, with no group or other write permission (`(st_mode & 0022) == 0`; `0700` recommended).
- `file_name` MUST be a single direct-child name of 1..127 characters from `[A-Za-z0-9._-]`; `.` and `..` and any `/` are rejected.
- The file is opened relative to an already-opened directory fd (`openat`) with `O_NOFOLLOW`; it MUST be a regular file owned by `trusted_uid`, with no group or other write permission (`(st_mode & 0022) == 0`; `0600` recommended), and no larger than 64 KiB.
- Symlinks, path traversal components, non-regular files (directories, devices, FIFOs, sockets) and files/directories with untrusted owners or group/other write bits are rejected (`HA_ERR_PERMISSION` / `HA_ERR_INVALID_ARGUMENT`).
- The loader never reads an environment variable and never accepts an app-writable path as the trusted root.

**Shared-UID note:** a `0600` registry file does not protect one app from another app running under the same OS UID. Same-UID deployments require the Launch Broker/channel binding described in `APP-IDENTITY-AUTH-v0.1`; this loader is only the protected-metadata input for that model.

## 4. Atomic replacement and partial-write handling

Installer requirements:

1. Write the complete content to a temporary file in the same directory with mode `0600`.
2. `fsync()` the file, then `rename()` it over the target registry file and `fsync()` the directory.
3. Never modify the live registry in place.

Loader behavior:

- Opens the root directory once and the registry file once relative to that directory fd; never re-resolves the path.
- Takes one `fstat()` size, then reads exactly that many bytes from the same descriptor into caller-provided scratch storage; a subsequent read must observe EOF. A file that grows or shrinks during the read is rejected (`HA_ERR_BAD_STATE`).
- Parses only after the entire file is read; requires the `END` marker and matching counts, so a truncated or half-written file is rejected.
- On any failure, `registry` is zeroed (`initialized == 0`), record/component storage is zeroed and both output counts are zero. A partially parsed registry is never observable.

## 5. Loader API

```c
ha_status_t ha_app_registry_load_file(
    const char *root_dir,
    const char *file_name,
    uint32_t trusted_uid,
    ha_app_registry_t *registry,
    ha_app_record_t *records, size_t record_capacity,
    ha_app_component_t *components, size_t component_capacity,
    size_t *out_app_count, size_t *out_component_count,
    uint8_t *scratch, size_t scratch_capacity);
```

- Caller owns all storage; the loader performs no allocation.
- `scratch_capacity` must be at least the file size and at most 64 KiB is accepted.
- `registry`, `records`, `components`, and both count outputs are zeroed on failure. The caller must not pass storage that is already in use.
- The returned `ha_app_registry_t` supports the existing `ha_app_registry_find`, `ha_app_registry_resolve_peer`, and `ha_app_registry_set_enabled` APIs.

## 6. Error mapping

| Status | Meaning |
|---|---|
| `HA_OK` | File loaded and fully validated |
| `HA_ERR_INVALID_ARGUMENT` | Bad pointer/capacity/name, malformed line or field, unknown record, count mismatch, missing `END`, non-regular file |
| `HA_ERR_NOT_SUPPORTED` | Header magic/version mismatch |
| `HA_ERR_LIMIT` | File/line/record/component exceeds limits or scratch is too small |
| `HA_ERR_BUSY` | Duplicate `app_id` or duplicate `(app_id, component_id)` |
| `HA_ERR_PERMISSION` | Wrong owner, group/other write bit, or symlink in root/file path |
| `HA_ERR_IO` | OS open/read failure |
| `HA_ERR_BAD_STATE` | File changed size during the single-descriptor read |

## 7. Non-goals for v1

- No package signature verification, no package-byte hashing, no installer authentication.
- No checksum or signature inside this file; the trusted directory ownership model is the integrity boundary.
- No daemon configuration/selection of the registry path or UID.
- No capability/permission grants; those remain separate runtime policy inputs.
- Component declarations are validated and stored, but not yet consumed by identity resolution or launch logic.
