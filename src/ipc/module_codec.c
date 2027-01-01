#include "hyperapps/module_codec.h"

#include <float.h>
#include <string.h>

_Static_assert(sizeof(double) == sizeof(uint64_t) && FLT_RADIX == 2 &&
                   DBL_MANT_DIG == 53 && DBL_MAX_EXP == 1024,
               "Module ABI v1 requires IEEE-754 binary64 double");

static void ha_module_write_u32(uint8_t *out, uint32_t value)
{
  out[0] = (uint8_t)(value >> 24);
  out[1] = (uint8_t)(value >> 16);
  out[2] = (uint8_t)(value >> 8);
  out[3] = (uint8_t)value;
}

static uint32_t ha_module_read_u32(const uint8_t *in)
{
  return ((uint32_t)in[0] << 24) | ((uint32_t)in[1] << 16) |
         ((uint32_t)in[2] << 8) | (uint32_t)in[3];
}

static void ha_module_write_u64(uint8_t *out, uint64_t value)
{
  uint32_t high = (uint32_t)(value >> 32);
  uint32_t low = (uint32_t)value;
  ha_module_write_u32(out, high);
  ha_module_write_u32(out + 4, low);
}

static uint64_t ha_module_read_u64(const uint8_t *in)
{
  return ((uint64_t)ha_module_read_u32(in) << 32) |
         (uint64_t)ha_module_read_u32(in + 4);
}

static int ha_module_utf8_valid(const uint8_t *data, size_t size)
{
  size_t i = 0u;
  while (i < size) {
    uint8_t a = data[i++];
    uint32_t codepoint;
    uint32_t minimum;
    size_t continuation;
    size_t j;
    if (a <= 0x7fu) continue;
    if (a >= 0xc2u && a <= 0xdfu) {
      codepoint = (uint32_t)(a & 0x1fu);
      minimum = 0x80u;
      continuation = 1u;
    } else if (a >= 0xe0u && a <= 0xefu) {
      codepoint = (uint32_t)(a & 0x0fu);
      minimum = 0x800u;
      continuation = 2u;
    } else if (a >= 0xf0u && a <= 0xf4u) {
      codepoint = (uint32_t)(a & 0x07u);
      minimum = 0x10000u;
      continuation = 3u;
    } else {
      return 0;
    }
    if (continuation > size - i) return 0;
    for (j = 0u; j < continuation; ++j) {
      uint8_t b = data[i++];
      if ((b & 0xc0u) != 0x80u) return 0;
      codepoint = (codepoint << 6) | (uint32_t)(b & 0x3fu);
    }
    if (codepoint < minimum || codepoint > 0x10ffffu ||
        (codepoint >= 0xd800u && codepoint <= 0xdfffu)) return 0;
  }
  return 1;
}

static ha_status_t ha_module_value_payload(
    const ha_module_value_t *value, const uint8_t **data,
    uint32_t *size, uint8_t scalar[8])
{
  uint64_t bits;
  if (value == NULL || data == NULL || size == NULL) return HA_ERR_INVALID_ARGUMENT;
  *data = scalar;
  *size = 0u;
  switch (value->type) {
    case HA_MODULE_VALUE_NULL:
      break;
    case HA_MODULE_VALUE_BOOL:
      if (value->as.boolean_value > 1u) return HA_ERR_INVALID_ARGUMENT;
      scalar[0] = value->as.boolean_value;
      *size = 1u;
      break;
    case HA_MODULE_VALUE_I64:
      memcpy(&bits, &value->as.i64_value, sizeof(bits));
      ha_module_write_u64(scalar, bits);
      *size = 8u;
      break;
    case HA_MODULE_VALUE_U64:
      ha_module_write_u64(scalar, value->as.u64_value);
      *size = 8u;
      break;
    case HA_MODULE_VALUE_F64:
      memcpy(&bits, &value->as.f64_value, sizeof(bits));
      ha_module_write_u64(scalar, bits);
      *size = 8u;
      break;
    case HA_MODULE_VALUE_UTF8:
      if (value->as.utf8.size > HA_MODULE_VALUE_MAX_PAYLOAD) return HA_ERR_LIMIT;
      if (value->as.utf8.size > 0u && value->as.utf8.data == NULL)
        return HA_ERR_INVALID_ARGUMENT;
      if (value->as.utf8.size > 0u &&
          !ha_module_utf8_valid((const uint8_t *)value->as.utf8.data,
                                value->as.utf8.size))
        return HA_ERR_INVALID_ARGUMENT;
      *data = (const uint8_t *)value->as.utf8.data;
      *size = value->as.utf8.size;
      break;
    case HA_MODULE_VALUE_BYTES:
      if (value->as.bytes.size > HA_MODULE_VALUE_MAX_PAYLOAD) return HA_ERR_LIMIT;
      if (value->as.bytes.size > 0u && value->as.bytes.data == NULL)
        return HA_ERR_INVALID_ARGUMENT;
      *data = (const uint8_t *)value->as.bytes.data;
      *size = value->as.bytes.size;
      break;
    case HA_MODULE_VALUE_HANDLE:
      ha_module_write_u64(scalar, value->as.handle);
      *size = 8u;
      break;
    default:
      return HA_ERR_INVALID_ARGUMENT;
  }
  return HA_OK;
}

ha_status_t ha_module_values_encode_v1(
    const ha_module_value_t *values, uint32_t value_count,
    uint8_t *output, size_t output_capacity, size_t *out_size)
{
  size_t offset = HA_MODULE_CODEC_V1_HEADER_SIZE;
  uint32_t i;
  if (output == NULL || out_size == NULL ||
      (value_count > 0u && values == NULL) ||
      value_count > HA_MODULE_VALUE_MAX_COUNT ||
      output_capacity < HA_MODULE_CODEC_V1_HEADER_SIZE)
    return HA_ERR_INVALID_ARGUMENT;
  output[0] = (uint8_t)(value_count >> 8);
  output[1] = (uint8_t)value_count;
  for (i = 0u; i < value_count; ++i) {
    uint8_t scalar[8] = {0u};
    const uint8_t *payload = NULL;
    uint32_t payload_size = 0u;
    ha_status_t status;
    if (values[i].struct_size < (uint32_t)sizeof(ha_module_value_t))
      return HA_ERR_INVALID_ARGUMENT;
    status = ha_module_value_payload(&values[i], &payload, &payload_size, scalar);
    if (status != HA_OK) return status;
    if (payload_size > HA_MODULE_VALUE_MAX_PAYLOAD ||
        offset > (size_t)HA_MODULE_CODEC_V1_MAX_ENCODED_SIZE -
                     HA_MODULE_CODEC_V1_VALUE_HEADER_SIZE - (size_t)payload_size ||
        (size_t)payload_size > output_capacity - offset ||
        output_capacity - offset - (size_t)payload_size <
            HA_MODULE_CODEC_V1_VALUE_HEADER_SIZE)
      return HA_ERR_LIMIT;
    output[offset] = (uint8_t)values[i].type;
    ha_module_write_u32(output + offset + 1u, payload_size);
    offset += HA_MODULE_CODEC_V1_VALUE_HEADER_SIZE;
    if (payload_size > 0u) {
      memcpy(output + offset, payload, payload_size);
      offset += payload_size;
    }
  }
  *out_size = offset;
  return HA_OK;
}

ha_status_t ha_module_values_decode_v1(
    const uint8_t *input, size_t input_size,
    ha_module_value_t *values, uint32_t value_capacity,
    uint32_t *out_value_count)
{
  uint32_t count;
  uint32_t i;
  size_t offset = HA_MODULE_CODEC_V1_HEADER_SIZE;
  if (input == NULL || out_value_count == NULL || input_size < 2u)
    return HA_ERR_INVALID_ARGUMENT;
  if (input_size > (size_t)HA_MODULE_CODEC_V1_MAX_ENCODED_SIZE)
    return HA_ERR_LIMIT;
  count = ((uint32_t)input[0] << 8) | (uint32_t)input[1];
  if (count > HA_MODULE_VALUE_MAX_COUNT || count > value_capacity ||
      (count > 0u && values == NULL)) return HA_ERR_LIMIT;
  for (i = 0u; i < count; ++i) {
    uint8_t type;
    uint32_t length;
    const uint8_t *payload;
    ha_module_value_t decoded;
    uint64_t bits;
    if (input_size - offset < HA_MODULE_CODEC_V1_VALUE_HEADER_SIZE)
      return HA_ERR_INVALID_ARGUMENT;
    type = input[offset];
    length = ha_module_read_u32(input + offset + 1u);
    offset += HA_MODULE_CODEC_V1_VALUE_HEADER_SIZE;
    if (length > HA_MODULE_VALUE_MAX_PAYLOAD) return HA_ERR_LIMIT;
    if ((size_t)length > input_size - offset) return HA_ERR_INVALID_ARGUMENT;
    payload = input + offset;
    memset(&decoded, 0, sizeof(decoded));
    decoded.struct_size = (uint32_t)sizeof(decoded);
    decoded.type = type;
    switch (type) {
      case HA_MODULE_VALUE_NULL:
        if (length != 0u) return HA_ERR_INVALID_ARGUMENT;
        break;
      case HA_MODULE_VALUE_BOOL:
        if (length != 1u || payload[0] > 1u) return HA_ERR_INVALID_ARGUMENT;
        decoded.as.boolean_value = payload[0];
        break;
      case HA_MODULE_VALUE_I64:
        if (length != 8u) return HA_ERR_INVALID_ARGUMENT;
        bits = ha_module_read_u64(payload);
        memcpy(&decoded.as.i64_value, &bits, sizeof(bits));
        break;
      case HA_MODULE_VALUE_U64:
        if (length != 8u) return HA_ERR_INVALID_ARGUMENT;
        decoded.as.u64_value = ha_module_read_u64(payload);
        break;
      case HA_MODULE_VALUE_F64:
        if (length != 8u) return HA_ERR_INVALID_ARGUMENT;
        bits = ha_module_read_u64(payload);
        memcpy(&decoded.as.f64_value, &bits, sizeof(bits));
        break;
      case HA_MODULE_VALUE_UTF8:
        if (!ha_module_utf8_valid(payload, length)) return HA_ERR_INVALID_ARGUMENT;
        decoded.as.utf8.data = (const char *)payload;
        decoded.as.utf8.size = length;
        break;
      case HA_MODULE_VALUE_BYTES:
        decoded.as.bytes.data = payload;
        decoded.as.bytes.size = length;
        break;
      case HA_MODULE_VALUE_HANDLE:
        if (length != 8u) return HA_ERR_INVALID_ARGUMENT;
        decoded.as.handle = ha_module_read_u64(payload);
        break;
      default:
        return HA_ERR_INVALID_ARGUMENT;
    }
    values[i] = decoded;
    offset += length;
  }
  if (offset != input_size) return HA_ERR_INVALID_ARGUMENT;
  *out_value_count = count;
  return HA_OK;
}
