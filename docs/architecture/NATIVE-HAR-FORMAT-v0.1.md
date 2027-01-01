# Native HAR Format v0.1

Status: implementation in progress

## Package layout

A Native HAR package is a directory containing:

- `manifest.txt`
- the executable named by `NATIVE`
- optional supporting data files

The package directory and executable must be owned by the configured trusted UID and must not be group- or other-writable.

## Manifest

All fields are ASCII. One or more single spaces separate fields. Lines end in LF.

```text
HAPKG 1
APP <app_id> <version>
NATIVE <component_id> <abi_major> <abi_minor> <relative_executable> <sha256_hex>
PERMISSION <permission_id>
PERMISSION <permission_id>
END <permission_count>
```

Rules:

- `app_id` and `component_id` use `[A-Za-z0-9_.-]`.
- `relative_executable` is a path below the package directory and cannot contain `..` path traversal.
- `sha256_hex` is exactly 64 hexadecimal characters.
- ABI major must be `1` in format v0.1.
- Permission declarations are exact identifiers; wildcards are invalid.
- `END` is the final line and must match the permission count.

The implementation validates package metadata and directory/executable ownership. Package content integrity SHA256 verification and package signature verification remain separate hardening steps before production enablement.
