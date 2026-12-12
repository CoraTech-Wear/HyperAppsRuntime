# Runtime Client SDK and HAIP v0.1

## Purpose

The Client SDK is frontend-neutral. It is shared by the current MiniApp adapter, a future LVGL adapter, command-line tools, and other local clients. It has no dependency on MiniApp, Falcon, QuickJS, Vue, LVGL, sockets, or a particular event loop.

## Ownership and threading

- A client instance belongs to exactly one host owner thread/event loop.
- All ha_client_* calls, including ha_client_deliver_response, must run on that owner thread.
- A transport implementation may read from a socket on another thread, but it must marshal decoded responses onto the client owner thread before calling ha_client_deliver_response.
- Response callbacks run synchronously inside ha_client_deliver_response, therefore on the owner thread.
- Never pass UI objects, JS engine objects, or pointers owned by another thread across this API. Payload buffers are borrowed for the duration of the call only.
- The transport send_request callback must enqueue/transmit without waiting for the response. It may return an immediate transport error.

## Request lifecycle

1. The host creates a client with a bounded max_pending_requests and transport callbacks.
2. The host marks the transport connected after its HAIP session is authenticated.
3. The host submits a request with stable service ID, method, and a complete JSON value for params.
4. The SDK allocates a monotonically increasing non-zero request ID and tracks the callback in a fixed-capacity pending table.
5. The transport adapter serializes the HAIP JSON envelope and sends it.
6. The adapter decodes a response and calls ha_client_deliver_response on the owner thread.
7. The SDK removes the pending entry before invoking the callback, allowing safe callback reentrancy.
8. Cancellation removes the pending entry and reports HA_ERR_CANCELLED. Disconnect completes all pending requests with HA_ERR_DISCONNECTED.

The current implementation is deliberately bounded and allocation-light: the pending table is allocated once at client creation. No per-request heap allocation is performed by the SDK.

## HAIP framing

HAIP v0.1 uses a four-byte unsigned big-endian payload length followed by exactly that many UTF-8 JSON bytes. The header excludes its own four bytes. The default maximum frame size is 1 MiB. The framing helper validates sizes but does not parse JSON or perform socket I/O.

Large file payloads must not be base64-encoded into JSON. File data channels and handle-based chunked transfer are a later protocol extension.

## Current implementation boundary

Implemented:
- Host-neutral C Client SDK lifecycle and bounded pending-request tracking.
- Async request submission through an injected transport callback.
- Response correlation, cancellation, disconnect completion, and owner-thread callback contract.
- HAIP length-prefix header encode/decode helpers.
- Portable HAIP JSON envelope codec with bounded JSON/depth and UTF-8 validation.
- Host-supplied trusted-peer HAIP session gate and session-ID enforcement.
- Optional Linux Unix Domain Socket stream I/O primitives with incremental nonblocking send/receive state.
- Optional Linux Unix Domain Socket listener lifecycle with nonblocking accept and inode-checked cleanup.
- Bounded poll-driven connection manager with per-client RX/TX buffers, peer-identity resolver, secure session-ID callback, hello/welcome handshake, and host callback dispatch.
- `socketpair()` transport framing tests and HAIP envelope/session unit tests.

Not implemented yet:
- Unix client connect lifecycle and reconnect loop.
- Production installed-app credential provisioning and service-level permission enforcement.
- Event subscriptions, service discovery, streaming/file data channels, and inter-app broker.
- MiniApp or LVGL adapters.

These are intentionally separate layers. The SDK must remain usable without linking any frontend or OS transport library.

## HAIP JSON envelope v0.1 (initial codec)

The portable `hyperapps/haip_message.h` codec is independent of sockets and frontends. The envelope is a JSON object with required `v` (currently `1`) and `type` fields, plus optional `id`, `session`, `app`, `service`, `method`, and `data`. Supported types are `hello`, `welcome`, `request`, `response`, `cancel`, `event`, `error`, `ping`, and `pong`. Request-like messages use non-zero request IDs; `hello` requires an app ID claim and `welcome` requires a non-zero session ID. The app ID is only a claim, not proof of identity: the Daemon must bind it to trusted Unix peer credentials and installed-app policy before granting access. The codec rejects unknown/duplicate envelope fields, unsupported versions, invalid UTF-8, malformed JSON, and nesting beyond `HAIP_JSON_MAX_DEPTH`. `data` is a borrowed raw JSON value; large binary data must use a separate channel.

## Linux Unix Domain Socket adapter (initial)

- `haip_unix_set_nonblocking()` preserves existing descriptor flags.
- `haip_unix_get_peer_credentials()` retrieves kernel-provided PID/UID/GID via Linux SO_PEERCRED; the host still maps these credentials to an installed app identity.
- `haip_unix_tx_init()` + `haip_unix_tx_flush()` retain partial-write progress; the payload remains borrowed until the send completes.
- `haip_unix_rx_init()` + `haip_unix_rx_read()` incrementally collect a four-byte frame header and a bounded payload into caller-provided storage.
- `HA_ERR_BUSY` means retry after the descriptor becomes writable/readable; `HA_ERR_DISCONNECTED` signals peer closure/reset.

The stream I/O helpers do not create or own sockets, poll descriptors, spawn threads, allocate buffers, parse JSON, or authenticate peers. The optional listener helper creates a nonblocking listener, accepts one client per call, marks accepted descriptors nonblocking and close-on-exec, and removes its path on close only when the path still refers to the recorded socket inode. It never replaces an existing filesystem entry. The daemon must set a restrictive process umask before opening the listener and place the socket under a private runtime directory; the API deliberately avoids changing process-global umask or chmodding a path after bind. The host still owns accepted descriptors and must integrate them into its event loop, preserve transmit payload lifetime, and marshal decoded messages to the Client SDK owner thread. Multi-client event-loop management and peer authentication remain separate work.

Build and run the Linux transport and portable envelope tests with:

```sh
cmake -S . -B build -DHA_ENABLE_UNIX_SOCKET=ON -DHA_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

## HAIP session gate (initial)

The portable session gate accepts a hello only when the claimed app ID matches a trusted app ID supplied by the host. That trusted identity must be resolved by the Linux Daemon from the connected socket's peer credentials (for example, SO_PEERCRED) and the installed-app registry; never trust the app ID string by itself. The host supplies a non-zero session ID generated by a cryptographically secure source. The gate issues the welcome message and then requires every subsequent message to carry the exact session ID. It does not retrieve OS credentials, generate random values, persist sessions, or perform service authorization. Session APIs are host-owner-thread-only.


## Linux HAIP connection manager (initial)

The optional `haip_connection_manager.h` layer owns no heap memory and creates no threads. The host supplies a bounded slot array and per-slot receive/transmit buffers. A single owner thread calls `haip_connection_manager_poll_once()`; identity, session-ID, and message callbacks execute synchronously on that same thread.

On accept, the manager reads SO_PEERCRED and asks the host's identity resolver to map the kernel PID/UID/GID to an installed app ID. The first frame must be a matching HAIP hello. The manager obtains a session ID from the host callback (which must use a CSPRNG), validates the hello, and queues a welcome frame. While that frame is pending, reads from that client are paused. Later frames must carry the authenticated session ID before the host message callback is invoked.

The manager has a bounded slot count (at most `HAIP_CONNECTION_MANAGER_MAX_CLIENTS`) and one in-flight outbound frame per client. A busy outbound slot returns `HA_ERR_BUSY`; callers must retry after the poll loop flushes it. The host callback can use `haip_connection_manager_send()` to enqueue a response/event/error. The manager is not yet a full Daemon: it does not implement client-side connect/reconnect, persistent app registration, service discovery/authorization, request routing, worker scheduling, or service lifecycle management.