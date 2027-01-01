#include "hyperapps/module_haip_adapter.h"

#include <string.h>

static const char b64_alphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static int b64_value(unsigned char ch) {
  if (ch >= 'A' && ch <= 'Z') return (int)(ch - 'A');
  if (ch >= 'a' && ch <= 'z') return (int)(ch - 'a') + 26;
  if (ch >= '0' && ch <= '9') return (int)(ch - '0') + 52;
  if (ch == '+') return 62;
  if (ch == '/') return 63;
  return -1;
}

static ha_status_t b64_encode_json(const uint8_t *src, size_t size,
                                   char *out, size_t cap, size_t *used) {
  size_t i = 0u, n = 0u, encoded_size;
  if (src == NULL || out == NULL || used == NULL) return HA_ERR_INVALID_ARGUMENT;
  if (size > (SIZE_MAX - 2u) / 4u * 3u) return HA_ERR_LIMIT;
  encoded_size = ((size + 2u) / 3u) * 4u;
  if (encoded_size > cap || cap - encoded_size < 2u) return HA_ERR_LIMIT;
  out[n++] = '"';
  while (i < size) {
    size_t remain = size - i;
    uint32_t a = src[i++];
    uint32_t b = remain > 1u ? src[i++] : 0u;
    uint32_t c = remain > 2u ? src[i++] : 0u;
    uint32_t v = (a << 16) | (b << 8) | c;
    out[n++] = b64_alphabet[(v >> 18) & 63u];
    out[n++] = b64_alphabet[(v >> 12) & 63u];
    out[n++] = remain > 1u ? b64_alphabet[(v >> 6) & 63u] : '=';
    out[n++] = remain > 2u ? b64_alphabet[v & 63u] : '=';
  }
  out[n++] = '"';
  *used = n;
  return HA_OK;
}

static ha_status_t b64_decode_json(const char *src, size_t size,
                                   uint8_t *out, size_t cap, size_t *used) {
  size_t i, n = 0u, chars;
  if (src == NULL || out == NULL || used == NULL || size < 2u ||
      src[0] != '"' || src[size - 1u] != '"') return HA_ERR_INVALID_ARGUMENT;
  chars = size - 2u;
  if (chars == 0u || (chars % 4u) != 0u) return HA_ERR_INVALID_ARGUMENT;
  if ((chars / 4u) > (SIZE_MAX / 3u)) return HA_ERR_LIMIT;
  if ((chars / 4u) * 3u > cap + (cap <= SIZE_MAX - 2u ? 2u : 0u))
    return HA_ERR_LIMIT;
  for (i = 1u; i + 1u < size; i += 4u) {
    int a = b64_value((unsigned char)src[i]);
    int b = b64_value((unsigned char)src[i + 1u]);
    int c = src[i + 2u] == '=' ? -2 : b64_value((unsigned char)src[i + 2u]);
    int d = src[i + 3u] == '=' ? -2 : b64_value((unsigned char)src[i + 3u]);
    int last = (i + 4u == size - 1u);
    uint32_t v;
    if (a < 0 || b < 0 || c == -1 || d == -1 ||
        (!last && (c < 0 || d < 0)) || (c == -2 && d != -2) ||
        (c == -2 && (b & 15) != 0) ||
        (d == -2 && c >= 0 && (c & 3) != 0))
      return HA_ERR_INVALID_ARGUMENT;
    v = ((uint32_t)a << 18) | ((uint32_t)b << 12) |
        ((uint32_t)(c < 0 ? 0 : c) << 6) |
        (uint32_t)(d < 0 ? 0 : d);
    if (n >= cap) return HA_ERR_LIMIT;
    out[n++] = (uint8_t)(v >> 16);
    if (c >= 0) {
      if (n >= cap) return HA_ERR_LIMIT;
      out[n++] = (uint8_t)(v >> 8);
    }
    if (d >= 0) {
      if (n >= cap) return HA_ERR_LIMIT;
      out[n++] = (uint8_t)v;
    }
  }
  *used = n;
  return HA_OK;
}

static ha_status_t map_kind(uint8_t kind, haip_message_type_t *type) {
  switch (kind) {
    case HA_MODULE_MESSAGE_CALL: *type = HAIP_MSG_REQUEST; return HA_OK;
    case HA_MODULE_MESSAGE_RESPONSE: *type = HAIP_MSG_RESPONSE; return HA_OK;
    case HA_MODULE_MESSAGE_CANCEL: *type = HAIP_MSG_CANCEL; return HA_OK;
    case HA_MODULE_MESSAGE_EVENT: *type = HAIP_MSG_EVENT; return HA_OK;
    default: return HA_ERR_NOT_SUPPORTED;
  }
}

ha_status_t ha_module_haip_encode(
    const uint8_t *wire, size_t wire_size, uint64_t session_id,
    const char *interface_id, const char *method_id,
    char *data_json, size_t data_cap, char *out, size_t out_cap,
    size_t *out_size) {
  ha_module_envelope_t env;
  haip_message_t msg;
  ha_status_t st;
  size_t data_size = 0u;
  if (wire == NULL || session_id == 0u || data_json == NULL ||
      out == NULL || out_size == NULL) return HA_ERR_INVALID_ARGUMENT;
  st = ha_module_envelope_decode_v1(wire, wire_size, &env);
  if (st != HA_OK) return st;
  memset(&msg, 0, sizeof(msg));
  st = map_kind(env.kind, &msg.type);
  if (st != HA_OK) return st;
  if ((env.kind == HA_MODULE_MESSAGE_CALL || env.kind == HA_MODULE_MESSAGE_EVENT) &&
      (interface_id == NULL || method_id == NULL ||
       interface_id[0] == '\0' || method_id[0] == '\0'))
    return HA_ERR_INVALID_ARGUMENT;
  if (env.kind != HA_MODULE_MESSAGE_CALL && env.kind != HA_MODULE_MESSAGE_EVENT &&
      ((interface_id != NULL && interface_id[0] != '\0') ||
       (method_id != NULL && method_id[0] != '\0')))
    return HA_ERR_INVALID_ARGUMENT;
  st = b64_encode_json(wire, wire_size, data_json, data_cap, &data_size);
  if (st != HA_OK) return st;
  msg.request_id = env.request_id;
  msg.session_id = session_id;
  if (interface_id != NULL) {
    size_t n = strlen(interface_id);
    if (n > HAIP_SERVICE_ID_MAX) return HA_ERR_LIMIT;
    memcpy(msg.service_id, interface_id, n + 1u);
  }
  if (method_id != NULL) {
    size_t n = strlen(method_id);
    if (n > HAIP_METHOD_MAX) return HA_ERR_LIMIT;
    memcpy(msg.method, method_id, n + 1u);
  }
  msg.data_json = data_json;
  msg.data_json_size = data_size;
  return haip_message_encode(&msg, out, out_cap, out_size);
}

ha_status_t ha_module_haip_decode(
    const haip_message_t *msg, uint8_t *storage, size_t storage_cap,
    ha_module_envelope_t *out) {
  size_t wire_size = 0u;
  ha_module_envelope_t decoded;
  haip_message_type_t expected;
  ha_status_t st;
  if (msg == NULL || storage == NULL || out == NULL ||
      msg->session_id == 0u || msg->data_json == NULL)
    return HA_ERR_INVALID_ARGUMENT;
  st = b64_decode_json(msg->data_json, msg->data_json_size,
                       storage, storage_cap, &wire_size);
  if (st != HA_OK) return st;
  st = ha_module_envelope_decode_v1(storage, wire_size, &decoded);
  if (st != HA_OK) return st;
  st = map_kind(decoded.kind, &expected);
  if (st != HA_OK || expected != msg->type ||
      decoded.request_id != msg->request_id)
    return HA_ERR_ABI_MISMATCH;
  if (decoded.kind == HA_MODULE_MESSAGE_CALL ||
      decoded.kind == HA_MODULE_MESSAGE_EVENT) {
    if (msg->service_id[0] == '\0' || msg->method[0] == '\0')
      return HA_ERR_INVALID_ARGUMENT;
    if (msg->service_id[HAIP_SERVICE_ID_MAX] != '\0' ||
        msg->method[HAIP_METHOD_MAX] != '\0')
      return HA_ERR_INVALID_ARGUMENT;
  } else if (msg->service_id[0] != '\0' || msg->method[0] != '\0') {
    /* RESPONSE and CANCEL carry correlation only, never routing metadata. */
    return HA_ERR_INVALID_ARGUMENT;
  }
  *out = decoded;
  return HA_OK;
}
