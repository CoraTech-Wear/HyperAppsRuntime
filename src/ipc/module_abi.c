#include "hyperapps/module_abi.h"

#include <string.h>

static int valid_identifier(const char *value, uint32_t size, uint32_t maximum,
                            int allow_dot) {
  uint32_t i;
  if (value == NULL || size == 0u || size > maximum) return 0;
  for (i = 0u; i < size; ++i) {
    unsigned char ch = (unsigned char)value[i];
    if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
          (ch >= '0' && ch <= '9') || ch == '_' || ch == '-' ||
          (allow_dot && ch == '.'))) return 0;
  }
  return 1;
}

static int valid_utf8(const unsigned char *data, uint32_t size) {
  uint32_t i = 0u;
  if (data == NULL && size != 0u) return 0;
  while (i < size) {
    unsigned char a = data[i++];
    if (a <= 0x7fu) continue;
    if (a >= 0xc2u && a <= 0xdfu) {
      if (i >= size || (data[i++] & 0xc0u) != 0x80u) return 0;
    } else if (a >= 0xe0u && a <= 0xefu) {
      unsigned char b, c;
      if (i + 1u >= size) return 0;
      b = data[i++]; c = data[i++];
      if ((b & 0xc0u) != 0x80u || (c & 0xc0u) != 0x80u ||
          (a == 0xe0u && b < 0xa0u) || (a == 0xedu && b >= 0xa0u)) return 0;
    } else if (a >= 0xf0u && a <= 0xf4u) {
      unsigned char b, c, d;
      if (i + 2u >= size) return 0;
      b = data[i++]; c = data[i++]; d = data[i++];
      if ((b & 0xc0u) != 0x80u || (c & 0xc0u) != 0x80u ||
          (d & 0xc0u) != 0x80u || (a == 0xf0u && b < 0x90u) ||
          (a == 0xf4u && b >= 0x90u)) return 0;
    } else {
      return 0;
    }
  }
  return 1;
}

ha_status_t ha_module_value_validate(const ha_module_value_t *value) {
  if (value == NULL || value->struct_size < (uint32_t)sizeof(*value))
    return HA_ERR_INVALID_ARGUMENT;
  switch ((ha_module_value_type_t)value->type) {
    case HA_MODULE_VALUE_NULL:
    case HA_MODULE_VALUE_I64:
    case HA_MODULE_VALUE_U64:
    case HA_MODULE_VALUE_F64:
    case HA_MODULE_VALUE_HANDLE:
      return HA_OK;
    case HA_MODULE_VALUE_BOOL:
      return value->as.boolean_value <= 1u ? HA_OK : HA_ERR_INVALID_ARGUMENT;
    case HA_MODULE_VALUE_BOOL:
      return value->as.boolean_value <= 1u ? HA_OK : HA_ERR_INVALID_ARGUMENT;
    case HA_MODULE_VALUE_UTF8:
      if (value->as.utf8.size > HA_MODULE_VALUE_MAX_PAYLOAD)
        return HA_ERR_LIMIT;
      return valid_utf8((const unsigned char *)value->as.utf8.data,
                        value->as.utf8.size) ? HA_OK : HA_ERR_INVALID_ARGUMENT;
    case HA_MODULE_VALUE_BYTES:
      if (value->as.bytes.size > HA_MODULE_VALUE_MAX_PAYLOAD)
        return HA_ERR_LIMIT;
      return (value->as.bytes.data != NULL || value->as.bytes.size == 0u)
                 ? HA_OK : HA_ERR_INVALID_ARGUMENT;
    default:
      return HA_ERR_INVALID_ARGUMENT;
  }
}

ha_status_t ha_module_call_validate(const ha_module_call_t *call) {
  uint32_t i;
  size_t total_payload = 0u;
  if (call == NULL || call->struct_size < (uint32_t)sizeof(*call) ||
      !valid_identifier(call->interface_id, call->interface_id_size,
                        HA_MODULE_INTERFACE_ID_MAX, 1) ||
      !valid_identifier(call->method_id, call->method_id_size,
                        HA_MODULE_METHOD_ID_MAX, 1) ||
      call->interface_major == 0u ||
      call->argument_count > HA_MODULE_VALUE_MAX_COUNT ||
      (call->argument_count != 0u && call->arguments == NULL) ||
      call->completion == NULL) return HA_ERR_INVALID_ARGUMENT;
  for (i = 0u; i < call->argument_count; ++i) {
    const ha_module_value_t *value = &call->arguments[i];
    ha_status_t value_status = ha_module_value_validate(value);
    size_t payload_size = 0u;
    if (value_status != HA_OK) return value_status;
    if (value->type == HA_MODULE_VALUE_UTF8)
      payload_size = value->as.utf8.size;
    else if (value->type == HA_MODULE_VALUE_BYTES)
      payload_size = value->as.bytes.size;
    if (payload_size > HA_MODULE_CALL_MAX_PAYLOAD - total_payload)
      return HA_ERR_LIMIT;
    total_payload += payload_size;
  }
  return HA_OK;
}
