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
- Fake transport unit-test coverage.

Not implemented yet:
- Unix Domain Socket transport and reconnect loop.
- HAIP JSON envelope serializer/parser and authentication handshake.
- App identity credential provisioning and permission enforcement.
- Event subscriptions, service discovery, streaming/file data channels, and inter-app broker.
- MiniApp or LVGL adapters.

These are intentionally separate layers. The SDK must remain usable without linking any frontend or OS transport library.
