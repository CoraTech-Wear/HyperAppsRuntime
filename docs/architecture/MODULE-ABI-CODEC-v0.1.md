# HyperApps Module ABI value codec v1

**Status:** Initial wire-format contract implemented in Runtime Core  
**Header:** `include/hyperapps/module_codec.h`  
**Implementation:** `src/ipc/module_codec.c`

## Scope

This codec serializes typed argument/result values. It is not a complete Module ABI call envelope and does not define transport framing, authentication, interface discovery or request correlation. HAIP remains responsible for authenticated transport sessions; the Module Router will bind the authenticated session principal to the call envelope.

C structures and pointers are never copied to the wire. Decoded string and byte values borrow from the input frame and must not outlive it.

## Wire format

All integer fields are unsigned big-endian unless a value's type says otherwise.

~~~text
ValueList:
  count        u16
  values       Value[count]

Value:
  type         u8
  payload_size u32
  payload      byte[payload_size]
~~~

| Type ID | Meaning | Payload |
|---:|---|---|
| 0 | Null | Empty |
| 1 | Boolean | One byte, exactly 0 or 1 |
| 2 | Signed 64-bit integer | Two's-complement bit pattern, 8 bytes, big-endian |
| 3 | Unsigned 64-bit integer | 8 bytes, big-endian |
| 4 | Float64 | IEEE-754 binary64 bit pattern, 8 bytes, big-endian |
| 5 | UTF-8 | Valid UTF-8 bytes; not NUL-terminated |
| 6 | Bytes | Opaque bytes |
| 7 | Data handle | Runtime-issued opaque 64-bit handle, big-endian |

The decoder rejects unknown type IDs, incorrect fixed-size payloads, invalid booleans, malformed UTF-8, truncated frames, trailing bytes and over-limit lengths.

## Resource limits

- At most 64 values per list.
- At most 65,536 bytes per UTF-8 or Bytes value.
- At most 1 MiB of aggregate variable-length payload per call.
- The encoded list has a bounded maximum size including per-value framing overhead.
- Callers provide output storage; the codec does not allocate.

The limits are checked before payload copies. The caller must still enforce the maximum HAIP frame size and per-client queue quotas.

## API ownership

`ha_module_values_encode_v1` validates and encodes local values into caller-owned storage. `ha_module_values_decode_v1` writes decoded value descriptors into caller-owned storage; UTF-8 and Bytes members point into the original input frame.

The caller must keep the input frame alive while using borrowed decoded payloads. To retain data, copy it or request a Runtime-managed data handle with explicit rights.

## Deliberate non-goals for v1

- No raw pointer, native object, function pointer or VM linear-memory offset is serialized.
- No shared mutable VM heap.
- No implicit shared-memory transfer.
- No transport-specific HAIP envelope is encoded here.
- No allocation or hidden global state.
