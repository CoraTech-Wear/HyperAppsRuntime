# Module ABI over HAIP v0.1

**Status:** Mapping specification; session-safe Pending correlation implemented, daemon dispatch integration pending  
**Scope:** Local Native/WASM module RPC over the existing HAIP v0.1 JSON stream  
**Non-goal:** Defining the future bulk-data channel

## 1. Existing protocol boundary

HAIP v0.1 frames one UTF-8 JSON value with a four-byte big-endian length prefix. Its message envelope carries an authenticated session ID, request ID, message type, service ID, method ID, and a generic JSON `data` value.

Module Envelope v1 is a separate binary format with its own 24-byte header and opaque payload. It MUST NOT be copied as raw bytes into a JSON string, nor may its 24-byte header be added as a second frame around HAIP. The transport adapter translates between the two representations.

## 2. Message mapping

| Module Envelope kind | HAIP message type | Required HAIP fields |
|---|---|---|
| CALL | REQUEST | session, request ID, service/interface ID, method ID, data |
| RESPONSE | RESPONSE | session, request ID, data |
| CANCEL | CANCEL | session, request ID |
| EVENT | EVENT | session, request ID, service/interface ID, event/method ID, data |

The adapter MUST reject zero IDs and mismatches between the HAIP request ID and the decoded Module Envelope request ID. Session IDs are supplied by the authenticated HAIP session layer; they are never taken from application payloads.

For CALL and EVENT, HAIP `service` carries the Module ABI interface ID and `method` carries the method/event ID. The trusted Module Router resolves the provider from the authenticated caller and registered routes. A client-supplied provider app ID is not part of this mapping and MUST NOT select a provider.

## 3. Request ID scope and Runtime correlation

**HAIP request IDs are scoped to an authenticated session, not globally unique.** Therefore, the Runtime MUST NOT use an untrusted caller's HAIP request ID as the sole key in the global Pending table.

The Runtime dispatch path MUST allocate a fresh, nonzero, Runtime-wide 64-bit correlation ID for every accepted module call. Allocation MUST avoid IDs currently present in the Pending table and MUST fail with `HA_ERR_LIMIT` if it cannot safely allocate one. The Runtime-wide ID is written into the provider-facing Module Envelope and provider-facing HAIP request. It is the only ID used as the Pending table key.

The Pending entry and dispatch context MUST preserve all of the following separately:

- caller authenticated app ID;
- caller HAIP session ID;
- caller's original HAIP request ID;
- provider authenticated app ID;
- provider HAIP session ID once selected;
- Runtime-wide correlation ID.

On provider RESPONSE, the Runtime validates the provider session and Runtime-wide correlation ID, completes the matching Pending entry, and sends the result to the original caller session using the caller's original request ID. It MUST NOT forward the provider's session ID to the caller. On caller CANCEL, lookup is performed using the caller session ID plus caller request ID, then the Runtime-wide ID is used for provider cancellation.

A response or cancellation from the wrong provider session MUST be rejected. Late, duplicate, or unknown responses MUST NOT complete another request. Closing either endpoint session MUST revoke the corresponding pending calls: caller-session closure cancels provider work; provider-session closure completes caller requests with `HA_ERR_DISCONNECTED`.

The Pending table now allocates nonzero Runtime-wide IDs, skips IDs that are still active (including wraparound), and is owner-thread-only. Each entry stores caller app/session/original request ID and provider app/session separately. Provider completion checks the authenticated provider session; caller cancellation is keyed by caller session plus original request ID. Caller teardown cancels provider work without invoking a callback into a destroyed caller context. Provider teardown completes only calls bound to that exact provider session. Results are validated, including typed values, and error responses are forbidden from carrying result values. If multi-threaded dispatch is introduced later, allocation and table mutation must be serialized or protected by an explicit synchronization design.

## 4. Payload representation

For the current JSON-only HAIP transport, the Module Envelope v1 byte sequence is represented as a single base64 JSON string in HAIP `data`. This preserves the Module Envelope's versioned semantics without exposing C structures or pointers and avoids introducing another framing layer.

The adapter MUST:
- validate the binary envelope before encoding;
- strictly decode base64 (reject invalid alphabet, padding, and non-canonical trailing bits);
- validate the decoded Module Envelope before returning it;
- require the HAIP and Module Envelope message kinds and request IDs to agree;
- enforce both `HAIP_DEFAULT_MAX_FRAME_SIZE` and `HA_MODULE_ENVELOPE_V1_MAX_PAYLOAD`;
- reject payloads whose base64 expansion plus JSON metadata exceeds the HAIP frame limit;
- treat decoded payload storage as caller-owned and document its lifetime.

This means the JSON-over-HAIP path has a lower maximum binary payload than the Module Envelope format's theoretical limit. Large byte arrays and streams MUST use opaque Runtime data handles / a separately negotiated bulk-data transport in a later milestone; they must not bypass HAIP limits.

## 5. Error handling

Malformed or mismatched transport messages fail closed with `HA_ERR_INVALID_ARGUMENT`, `HA_ERR_ABI_MISMATCH`, or `HA_ERR_LIMIT` as appropriate. Authentication and authorization remain the responsibility of the HAIP session and Module Router layers. The adapter does not authenticate a peer, authorize an interface, or infer caller identity from JSON.

## 6. Implementation sequence

1. Add a host-neutral adapter API that maps Module Envelope v1 to/from HAIP message values.
2. Add strict base64 and cross-layer consistency tests, including type and request-ID mismatches and frame-size boundaries.
3. Add a Runtime-wide correlation allocator and a Pending keying contract that preserves caller and provider session bindings.
4. Integrate route resolution, authorization, pending registration, provider dispatch, response forwarding, cancellation, timeout, and session/process teardown in a host-neutral dispatcher.
5. Add negotiated bulk-data handles/channels before claiming full 1 MiB payload support.
