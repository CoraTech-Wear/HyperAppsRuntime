# Cora Platform Installer Specification v0.1

Status: Draft architecture specification  
Target repository: `CoraTech-Wear/HyperAppsRuntime`  
Target branch: `feature/native-runtime-v0.1`

## 1. Purpose and boundary

Cora Platform Installer (CPI) installs and maintains the complete Cora Platform stack on a supported device. It is not an Apps Gallery component installer and must work before HyperAppsRuntime is present.

CPI owns:
- first installation of the platform base and selected platform components;
- in-place platform upgrade;
- integrity verification and repair;
- platform removal, with explicit preservation of user data;
- migration between supported platform layout versions.

CPI does not flash or replace the underlying Linux/Yocto operating system in v0.1. OS image provisioning is a separate future product workflow.

Apps Gallery remains responsible for user applications and optional app-level extensions after the platform is installed. Permission Center remains a platform application and is not the installer or permission authority.

## 2. Architecture

CPI is split into two layers:

1. **Installer Core** — standalone native executable and reusable C11 library. It must not link against HyperAppsRuntime, HyperUI, MiniApp, QuickJS, or any platform service that it is responsible for installing.
2. **Installer UI** — optional frontend that communicates with Installer Core over a narrow local control interface. A pre-runtime installation must remain possible without this UI; the first bootstrap may use a simple native/terminal frontend. A MiniApp frontend may be added only for maintenance after a compatible runtime is available.

The core is responsible for device detection, manifest validation, dependency resolution, package verification, staging, filesystem deployment, platform integration, transaction journaling, recovery, and reporting.

No package-provided shell script or arbitrary post-install command is executed. Platform integration operations are selected from a small, versioned, allow-listed action set implemented by Installer Core.

## 3. Supported target identity

A target is identified by a tuple, not by CPU architecture alone:

- OS family and minimum kernel/API level;
- CPU architecture and ABI (including ARM hard-float where relevant);
- libc family and ABI/version constraints;
- endianness;
- platform/device profile;
- required filesystem capabilities.

Initial target profiles must be independently built and tested. In particular:
- X5: ARMv7 hard-float + glibc profile;
- E7Pro: RV1106 ARMv7 + Buildroot/uClibc profile.

A generic ARMv7 build is not evidence of E7Pro compatibility. The installer must reject a package whose target constraints do not match the detected device. Unknown libc or ABI must fail closed rather than guess.

## 4. Platform layout

The default managed root is:

```text
/userdisk/HyperApps_Root/
  bin/
    installer/
    runtime/
  config/
    org.coratech.hyperapps/
    org.coratech.hyperfile/
    org.coratech.hyperapps.videoplayer/
  storage/
    apps/
    platform/
    user/
  temp/
  state/
    install-state.json
    transaction/
    logs/
```

The installer executable may initially be delivered outside this root so that it can bootstrap an absent or damaged platform. The exact bootstrap location is platform-profile-specific and must be recorded in the install state.

The installer must not silently migrate or delete legacy locations. Migration from existing HyperFile paths is a separately declared, journaled operation with preflight checks and a recoverable copy/rename strategy.

## 5. Repository and package model

A platform release is described by one immutable **Platform Release Manifest**. The manifest identifies the complete desired platform composition and references independently versioned component packages.

Each component package is a deterministic archive (ZIP in v0.1) with a `.cpa` extension. A package contains files only; it does not contain executable lifecycle scripts.

A release bundle contains:
- `platform-manifest.json`;
- detached manifest signature;
- component `.cpa` archives;
- `SHA256SUMS` for transport-level integrity;
- optional human-readable release notes.

SHA-256 detects corruption but is not authenticity. CPI must verify a detached signature against a built-in or securely provisioned trust store before trusting the manifest. Package hashes are then checked against the signed manifest. Unsigned manifests are rejected in production mode; any development override must be an explicit, visibly unsafe developer mode and must never be enabled by default.

### 5.1 Manifest example

The following is an illustrative v0.1 shape; field names and limits are normative, while values are examples.

```json
{
  "schema": "cora.platform.release/1",
  "releaseId": "cora-platform-0.1.0",
  "version": "0.1.0",
  "channel": "nightly",
  "createdAt": "2027-01-02T00:00:00Z",
  "minimumInstallerVersion": "0.1.0",
  "targets": [
    {
      "profile": "youdao-x5",
      "arch": "armv7",
      "abi": "gnueabihf",
      "libc": { "family": "glibc", "minimum": "2.23" }
    },
    {
      "profile": "youdao-e7pro",
      "arch": "armv7",
      "abi": "eabihf",
      "libc": { "family": "uclibc", "minimum": "0" }
    }
  ],
  "components": [
    {
      "id": "org.coratech.hyperapps.runtime",
      "version": "0.1.0",
      "required": true,
      "dependsOn": [],
      "package": "HyperAppsRuntime-0.1.0-armv7-e7pro.cpa",
      "sha256": "<64 lowercase hex characters>",
      "installRoot": "bin/runtime",
      "files": [
        {
          "path": "hyperapps-runtime",
          "type": "file",
          "mode": "0755",
          "sha256": "<64 lowercase hex characters>"
        }
      ],
      "actions": [
        { "type": "register-service", "id": "org.coratech.hyperapps.runtime" }
      ]
    }
  ]
}
```

### 5.2 Manifest validation

The parser must enforce:
- strict schema/version handling and bounded input size, nesting, strings, and component/file counts;
- unique component IDs and unique normalized package/file paths;
- valid semantic versions and target constraints;
- dependency references that resolve, with no cycles;
- package names that are relative basenames, not URLs or paths;
- install paths that are relative to a declared managed root;
- no absolute paths, empty path segments, `.`, `..`, control characters, or path traversal after normalization;
- file types and modes from an allow-list;
- required hashes and signature verification.

Unknown critical fields, unsupported schema versions, duplicate JSON keys, invalid UTF-8, symlink entries, hardlinks, device nodes, FIFOs, and path collisions are rejected. Archive extraction must defend against zip-slip and resource-exhaustion archives.

## 6. Dependency and installation plan

CPI resolves the dependency graph before changing the device. It produces a complete plan containing:
- target profile and detected environment;
- selected component versions;
- dependency order;
- required and available storage;
- files to add, replace, or preserve;
- service/configuration actions;
- migration steps and rollback feasibility.

The plan is shown to the user before any destructive or externally visible action. Required platform components cannot be deselected. Optional components may be omitted only when no required component depends on them.

## 7. Transaction and recovery model

Every install, upgrade, repair, migration, and uninstall is a transaction.

Transaction phases:
1. `PRECHECK` — detect target, verify free space, permissions, filesystem and current state.
2. `FETCH` — acquire packages into a private temporary directory.
3. `VERIFY` — verify manifest signature, package hashes, archive structure and per-file hashes.
4. `STAGE` — extract into a new versioned staging directory without touching active files.
5. `SNAPSHOT` — record previous file metadata and preserve files that will be replaced; user data is never part of automatic destructive cleanup.
6. `COMMIT` — atomically switch managed component directories or a version pointer where the filesystem supports it.
7. `INTEGRATE` — apply allow-listed service and startup registrations.
8. `VERIFY_INSTALLED` — verify deployed files and required service metadata.
9. `COMPLETE` — write the new install state and retain a bounded recovery record.

A durable journal is written before each state transition and flushed before the operation it describes. On restart, CPI examines the journal and either resumes a safe idempotent step or rolls back to the last committed state. It must never infer success from the presence of a directory alone.

Where atomic directory replacement is unavailable, use a same-filesystem staging/backup/rename sequence and document the weaker crash guarantees. Never delete the previous working version until the new version passes post-install verification.

## 8. Install, upgrade, repair and uninstall

### First install
- verify that the target profile is supported;
- verify required storage and writable managed locations;
- install required base components in dependency order;
- configure services and application entry points using profile-specific adapters;
- verify the installed state and emit a machine-readable report.

### Upgrade
- compare installed and target manifests;
- preserve user/application data and user-owned configuration;
- stage all changed components before commit;
- support rollback to the previous platform release if commit or verification fails.

### Repair
- compare installed files against the trusted installed manifest;
- report missing, modified and unexpected managed files;
- restore only files owned by the platform manifest;
- do not overwrite user data or unmanaged files.

### Uninstall
- require explicit confirmation;
- stop platform-managed services through the platform adapter;
- remove only files listed as platform-owned in the trusted install state;
- preserve user data by default;
- provide a separate explicit data-removal option with a clear summary and confirmation;
- retain installer recovery logs long enough to diagnose failures.

## 9. Installed state

The state file is generated by CPI, not accepted as authority from a downloaded package. It records:
- schema and installer version;
- platform release ID and manifest digest;
- detected target profile;
- installed component IDs, versions and package digests;
- owned file inventory and modes;
- service registrations managed by CPI;
- transaction ID and completion timestamp.

The state directory must be private to the installer/system owner. CPI rejects symlinked state roots and unsafe ownership/permissions. A damaged state file triggers recovery mode; it must not trigger automatic deletion or blind reinstall.

## 10. Security requirements

- Verify signed release metadata before parsing package-controlled paths as trusted input.
- Use a pinned trust root and define a key-rotation/revocation procedure.
- Download over TLS, but do not treat TLS as a substitute for signatures.
- Use bounded downloads, archive expansion limits, and disk-space preflight.
- Open files relative to trusted directory descriptors where supported; reject symlink traversal.
- Avoid shell command construction. Execute only fixed platform adapter operations with structured arguments.
- Run with the minimum privileges required; privilege elevation is delegated to a small platform-specific helper.
- Do not allow a package to choose arbitrary destination roots, ownership, service commands, or startup commands.
- Keep user data outside replaceable component directories.

## 11. Platform adapters

The portable Installer Core owns manifest, dependency, hash, transaction and state logic. Platform adapters provide narrowly scoped operations:
- environment and target-profile detection;
- filesystem durability and atomic replacement capabilities;
- privilege checks;
- service registration/start/stop;
- startup integration;
- free-space and filesystem capability queries.

The first implementation target is Linux/Buildroot. The adapter must avoid glibc-only APIs and be built against the actual target sysroot. E7Pro uClibc compatibility is a separate required CI target.

## 12. Implementation milestones

1. **M1 — Format and parser:** manifest schema, strict parser, path validation, target matching and dependency DAG tests.
2. **M2 — Package verifier:** signed manifest verification, SHA-256, bounded ZIP inspection and extraction into staging.
3. **M3 — Transaction engine:** journal, staging, commit, rollback and crash-recovery tests using a temporary root.
4. **M4 — Linux adapter:** target detection, safe filesystem operations and service integration abstraction.
5. **M5 — Bootstrap CLI:** install/status/plan/verify/repair commands; no dependency on Runtime.
6. **M6 — Platform release pipeline:** produce signed manifests and target-specific packages for X5 and E7Pro.
7. **M7 — UI:** maintenance and guided install UI over the Installer Core control API.
8. **M8 — Device acceptance:** install, upgrade, interrupted-install recovery, repair and uninstall tests on each supported device profile.

## 13. Acceptance criteria for v0.1

- Installer starts and reports status when HyperAppsRuntime is absent.
- A manifest for another ABI/libc/device profile is rejected before filesystem mutation.
- Invalid signature, hash mismatch, traversal path, dependency cycle, duplicate path and malformed archive are rejected.
- A simulated interruption at every transaction phase recovers to either the previous committed release or a clearly recoverable staging state.
- Upgrade failure leaves the previous working platform available.
- Repair changes only manifest-owned files.
- Uninstall preserves user data by default.
- CI builds and tests the portable core plus each target adapter against its actual toolchain/sysroot.
- Device acceptance is reported separately for X5 and E7Pro; CI cross-build success is not device verification.

## 14. Open implementation details

The following must be finalized during implementation, without weakening the security invariants above:
- exact signature algorithm and key encoding;
- ZIP library selection and decompression limits;
- service adapter contract for each supported Buildroot image;
- bootstrap executable location and privilege handoff;
- whether a platform release is one aggregate archive or a signed manifest plus component archives (the latter is the v0.1 default).
