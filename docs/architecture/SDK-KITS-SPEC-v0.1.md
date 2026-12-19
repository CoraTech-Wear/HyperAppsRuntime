# HyperApps SDK Kits Specification

**Version:** 0.1  
**Status:** Architecture baseline; implementation pending  
**Core:** C11, stable public C ABI  
**HyperVM dependency:** None

## 1. Purpose and layering

HyperApps SDK exposes frontend-independent capability APIs to Native HAR applications and frontend adapters. MiniApp is the first frontend adapter; LVGL may be another. All use the same versioned contracts. Native HAR apps do not need HyperVM, WAMR, Vue, Falcon, or an embedded JavaScript engine.

```text
Native HAR / MiniApp adapter / future LVGL adapter
                    |
             HyperApps SDK Kits
                    |
         Runtime Client Adapter / HAIP
                    |
 Runtime Daemon: identity, permissions, routing, lifecycle
                    |
       File / Net / Crypto / Credential services
                    |
           Linux / Buildroot / RTOS adapters
```

Kits define API semantics. Runtime services perform privileged work and enforce permissions on every request against the authenticated app identity. Client-side checks are not security boundaries. JSON carries bounded control metadata; large data uses handles or bounded data channels, never Base64 JSON.

## 1.1 App identity and authentication

The trusted app-identity boundary, Linux deployment profiles, HAIP handshake requirements, and acceptance tests are specified in [APP-IDENTITY-AUTH-v0.1.md](APP-IDENTITY-AUTH-v0.1.md). The current connection manager must remain fail-closed until that boundary is implemented; a hello `app_id` is never proof of identity.

## 2. Common API rules

- Public structures use `struct_size` and `abi_version` when extensible.
- Use opaque handles, explicit lengths, UTF-8 strings, documented ownership and lifetimes.
- Return stable Runtime status codes; document timeout, cancellation, partial I/O, and backpressure.
- Async completion is dispatched to the caller's owner thread.
- App identity comes from the authenticated Runtime session, never a client-supplied app ID.
- No arbitrary host paths, unrestricted shell API, or implicit privilege escalation.

Suggested permissions:
- FileKit: `file.read`, `file.write`, `file.manage`
- NetKit: `net.connect`
- CryptoKit: `crypto.hash`, `crypto.mac`, `crypto.encrypt`, `crypto.key.manage`
- CredentialKit: `credential.read`, `credential.write`, `credential.delete`, `credential.list`

## 3. FileKit

FileKit provides app-scoped and explicitly shared storage, not arbitrary device filesystem access.

Initial operations:
- Resolve app-private data, app cache, approved shared data, and temporary locations.
- Open/close, stat, list (paginated), read/write (bounded chunks), seek where supported.
- Create directories, copy, move, and remove under permission and root policy.
- Opaque file handles bound to app identity and session; reject cross-app handle reuse.
- Streaming/bulk transfer uses a data channel or bounded chunks.

Default storage layout:

```text
/userdisk/HyperApps_Root/
  bin/runtime/
  config/apps/
  config/runtime/
  storage/apps/<app-id>/
  storage/shared/cache/
  storage/shared/media/
  storage/shared/downloads/
  storage/system/
  temp/
```

Private roots are isolated. Traversal, absolute-path escape, symlink escape, and stale/cross-session handles must be blocked. Shared directories require explicit grants. Runtime-side copy/move stays inside the filesystem service rather than moving bytes through MiniApp.

Existing `/userdisk/HyperFile_Data` and Reader bookshelf data must remain intact. Initial integration does not silently move, rename, or delete data. Compatibility mapping and migration require a separate tested step.

## 4. NetKit

NetKit provides shared, bounded HTTP/HTTPS networking:
- GET/POST/PUT/PATCH/DELETE where supported; request/response headers and status.
- App-scoped cookie jars, timeouts, response-size limits, redirect limits.
- TLS certificate-chain and hostname validation enabled by default; no insecure fallback.
- Streaming upload/download and cooperative cancellation where supported.
- Proxy configuration and per-request override under policy.
- Optional host allowlists and bounded concurrency.

Authorization headers, cookies, tokens, and request bodies are redacted from logs by default. NetKit may manage transient HTTP cookies, but durable account secrets and refresh tokens belong in CredentialKit.

## 5. CryptoKit

CryptoKit exposes primitives, not a credential database:
- Secure random bytes from a platform CSPRNG; fail closed if unavailable.
- SHA-256, HMAC-SHA-256, constant-time comparison.
- Authenticated encryption/decryption (AES-256-GCM when supported).
- Opaque key handles and key generation only where a suitable backend exists.
- Signing/verification only for explicitly declared supported algorithms.

Algorithm availability is capability-reported. Never substitute weak randomness or silently downgrade crypto. Prefer maintained platform crypto backends; exact dependency/profile must be validated against target Buildroot toolchains. Key material is opaque and non-exportable by default.

## 6. CredentialKit

CredentialKit is a separate Runtime secret-store service, analogous in purpose to Linux Secret Service / a keyring. It manages secret lifecycle, app ownership, access policy, persistence, and expiry; CryptoKit supplies cryptographic primitives.

Initial operations:
- Store, retrieve, update, list non-secret metadata, and delete credentials.
- Support token/password/opaque-byte values, labels, service/account identifiers, optional expiry.
- Support named account profiles (e.g. multiple Bilibili accounts).
- App-private access by default. Cross-app sharing requires an explicit Runtime grant.
- Expired credentials are not returned as valid; deletion/revocation is explicit.
- Never expose another app's credential values or metadata.
- Redact secrets from logs, metrics, crash diagnostics, and ordinary events.

Example: HyperBili requests its own `bilibili` credential; Runtime verifies authenticated app identity and `credential.read`. Reader cannot enumerate or read HyperBili credentials. HyperBili retains Bilibili login/session semantics; CredentialKit only stores and protects the secret.

### Protection levels

CredentialKit uses a pluggable key-protection backend:
1. Hardware-backed secure element/key service, if genuinely available.
2. OS-protected key storage, if available and correctly permissioned.
3. Software-encrypted store using a device master key and restrictive file permissions as constrained fallback.

Runtime reports the active protection level. On Buildroot without TPM/secure element/OS keyring, software encryption at rest does **not** protect against root or a compromised Runtime. Never claim hardware-grade protection.

Store data under Runtime-owned private storage with restrictive permissions, authenticated integrity, atomic updates, and versioned metadata. Production readiness requires documented master-key provisioning, recovery/backup, rotation, and factory-reset behavior. No default master key may be embedded in source or app packages.

## 7. Service mapping

| Kit | Runtime implementation | Proposed service ID |
|---|---|---|
| FileKit | Filesystem service | `runtime.files` |
| NetKit | Network service | `runtime.net` |
| CryptoKit | Crypto service or platform backend | `runtime.crypto` |
| CredentialKit | Credential service backed by CryptoKit/key backend | `runtime.credentials` |

Each service publishes API version and capabilities. CredentialKit does not depend on NetKit. NetKit must not receive broad credential-store access; future mediated credential references may be added.

## 8. App migration

### HyperBili
- Move durable cookies/tokens/refresh credentials to CredentialKit.
- Use NetKit for HTTP, TLS, proxy, and transient cookie handling.
- Keep Bilibili login/session policy in HyperBili.
- Use CryptoKit only for supported signing, hashing, secure random, or local crypto.
- Never place secrets in manifests, source, logs, or long-lived UI state.

### Reader
- Use FileKit for bookshelf metadata, book files, progress, bookmarks, and app-private storage.
- Keep EPUB parsing, rendering, and Reader data model in Reader's Native HAR app/service.
- Preserve existing bookshelf data through compatibility mapping until a tested migration is approved.

## 9. Implementation order

1. SDK base: authenticated app identity, HAIP session, permission checks, Native C client API.
2. FileKit MVP: app-private roots, stat/list/open/read/write/close, bounded chunks, traversal/symlink tests.
3. NetKit MVP: HTTP/HTTPS, TLS validation, timeouts, response bounds, proxy/cookies.
4. CryptoKit MVP: CSPRNG, SHA-256, HMAC-SHA-256, capability reporting.
5. CredentialKit MVP: app-scoped encrypted store, CRUD, expiry, redaction, protection-level reporting.
6. HyperFile MiniApp adapter: thin SDK/HAIP bridge; preserve UI and JS-facing compatibility APIs.
7. Reader and HyperBili Native HAR migration: direct Kit use, no HyperVM dependency.

## 10. Acceptance criteria

- Native HAR apps link to the C SDK without HyperVM or frontend dependencies.
- MiniApp and future LVGL adapters use identical Kit contracts.
- Runtime checks every operation against authenticated app identity and grants.
- FileKit tests cover traversal, symlink escape, cross-app handles, partial I/O, disconnect cleanup.
- NetKit tests cover TLS failures, timeout, response/redirect bounds, and redaction.
- CryptoKit vectors pass; unavailable secure randomness/algorithms fail closed.
- CredentialKit tests cover app isolation, denial, expiry, tampering, atomic updates, deletion, and protection-level reporting.
- No secrets in logs/metrics/crash reports/events.
- Existing HyperFile/Reader data is untouched during initial integration.
- Host tests precede target validation; X5 results are reported separately.

## 11. Out of scope

- HyperVM/WASM bindings or component model.
- Credential-manager UI (service/API first; frontend UI can be added later).
- Cross-device credential sync or browser password-manager integration.
- Arbitrary filesystem access or unrestricted network proxying.
