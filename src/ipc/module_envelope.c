#include "hyperapps/module_envelope.h"

#include <string.h>

static void put16(uint8_t *p, uint16_t v) {
  p[0] = (uint8_t)(v >> 8);
  p[1] = (uint8_t)v;
}
static uint16_t get16(const uint8_t *p) {
  return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}
static void put32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)(v >> 24);
  p[1] = (uint8_t)(v >> 16);
  p[2] = (uint8_t)(v >> 8);
  p[3] = (uint8_t)v;
}
static uint32_t get32(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
         ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static void put64(uint8_t *p, uint64_t v) {
  put32(p, (uint32_t)(v >> 32));
  put32(p + 4, (uint32_t)v);
}
static uint64_t get64(const uint8_t *p) {
  return ((uint64_t)get32(p) << 32) | (uint64_t)get32(p + 4);
}
static int valid_kind(uint8_t kind) {
  return kind >= HA_MODULE_MESSAGE_CALL && kind <= HA_MODULE_MESSAGE_EVENT;
}
static int valid_status(int32_t status) {
  switch (status) {
    case HA_OK:
    case HA_ERR_INVALID_ARGUMENT:
    case HA_ERR_NOT_SUPPORTED:
    case HA_ERR_NO_MEMORY:
    case HA_ERR_BUSY:
    case HA_ERR_TIMEOUT:
    case HA_ERR_PERMISSION:
    case HA_ERR_IO:
    case HA_ERR_INTERNAL:
    case HA_ERR_BAD_STATE:
    case HA_ERR_ABI_MISMATCH:
    case HA_ERR_LIMIT:
    case HA_ERR_NOT_FOUND:
    case HA_ERR_CANCELLED:
    case HA_ERR_DISCONNECTED:
      return 1;
    default:
      return 0;
  }
}
static int valid_semantics(const ha_module_envelope_t *e) {
  if (e->flags != 0u || !valid_status(e->status)) return 0;
  switch (e->kind) {
    case HA_MODULE_MESSAGE_CALL:
    case HA_MODULE_MESSAGE_CANCEL:
    case HA_MODULE_MESSAGE_EVENT:
      return e->status == HA_OK &&
          (e->kind != HA_MODULE_MESSAGE_CANCEL || e->payload_size == 0u);
    case HA_MODULE_MESSAGE_RESPONSE:
      return 1;
    default:
      return 0;
  }
}

ha_status_t ha_module_envelope_encode_v1(
    const ha_module_envelope_t *e, uint8_t *out, size_t cap, size_t *out_size) {
  uint32_t status_bits;
  if (e == NULL || out == NULL || out_size == NULL || e->request_id == 0u ||
      !valid_kind(e->kind) || (e->payload_size != 0u && e->payload == NULL))
    return HA_ERR_INVALID_ARGUMENT;
  *out_size = 0u;
  if (!valid_semantics(e)) return HA_ERR_INVALID_ARGUMENT;
  if (e->payload_size > HA_MODULE_ENVELOPE_V1_MAX_PAYLOAD) return HA_ERR_LIMIT;
  if (cap < HA_MODULE_ENVELOPE_V1_HEADER_SIZE ||
      (size_t)e->payload_size > cap - HA_MODULE_ENVELOPE_V1_HEADER_SIZE)
    return HA_ERR_LIMIT;

  /* Preserve the exact int32_t bit pattern without an out-of-range cast. */
  memcpy(&status_bits, &e->status, sizeof(status_bits));
  out[0] = 'H'; out[1] = 'A'; out[2] = 'M'; out[3] = '1';
  put16(out + 4, 1u);
  out[6] = e->kind;
  out[7] = e->flags;
  put64(out + 8, e->request_id);
  put32(out + 16, status_bits);
  put32(out + 20, e->payload_size);
  if (e->payload_size != 0u)
    memcpy(out + HA_MODULE_ENVELOPE_V1_HEADER_SIZE, e->payload, e->payload_size);
  *out_size = HA_MODULE_ENVELOPE_V1_HEADER_SIZE + (size_t)e->payload_size;
  return HA_OK;
}

ha_status_t ha_module_envelope_decode_v1(
    const uint8_t *in, size_t size, ha_module_envelope_t *out) {
  uint32_t payload_size, status_bits;
  int32_t status;
  ha_module_envelope_t decoded;
  if (in == NULL || out == NULL || size < HA_MODULE_ENVELOPE_V1_HEADER_SIZE)
    return HA_ERR_INVALID_ARGUMENT;
  if (in[0] != 'H' || in[1] != 'A' || in[2] != 'M' || in[3] != '1' ||
      get16(in + 4) != 1u || !valid_kind(in[6]) || in[7] != 0u ||
      get64(in + 8) == 0u)
    return HA_ERR_INVALID_ARGUMENT;
  payload_size = get32(in + 20);
  if (payload_size > HA_MODULE_ENVELOPE_V1_MAX_PAYLOAD) return HA_ERR_LIMIT;
  if ((size_t)payload_size != size - HA_MODULE_ENVELOPE_V1_HEADER_SIZE)
    return HA_ERR_INVALID_ARGUMENT;

  status_bits = get32(in + 16);
  memcpy(&status, &status_bits, sizeof(status));
  decoded.kind = in[6];
  decoded.flags = in[7];
  decoded.request_id = get64(in + 8);
  decoded.status = status;
  decoded.payload_size = payload_size;
  decoded.payload = payload_size != 0u ? in + HA_MODULE_ENVELOPE_V1_HEADER_SIZE : NULL;
  if (!valid_semantics(&decoded)) return HA_ERR_INVALID_ARGUMENT;
  *out = decoded;
  return HA_OK;
}
