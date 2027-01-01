#include "hyperapps/module_codec.h"

#include <assert.h>
#include <string.h>

int main(void)
{
  static const char text[] = "HyperUI";
  static const uint8_t bytes[] = {0x00u, 0x7fu, 0xffu};
  static uint8_t oversized[HA_MODULE_VALUE_MAX_PAYLOAD + 1u];
  ha_module_value_t input[8];
  ha_module_value_t output[8];
  uint8_t wire[256];
  size_t wire_size = 0u;
  uint32_t output_count = 0u;

  memset(input, 0, sizeof(input));
  input[0].struct_size = sizeof(input[0]); input[0].type = HA_MODULE_VALUE_NULL;
  input[1].struct_size = sizeof(input[1]); input[1].type = HA_MODULE_VALUE_BOOL;
  input[1].as.boolean_value = 1u;
  input[2].struct_size = sizeof(input[2]); input[2].type = HA_MODULE_VALUE_I64;
  input[2].as.i64_value = INT64_C(-1234567890123);
  input[3].struct_size = sizeof(input[3]); input[3].type = HA_MODULE_VALUE_U64;
  input[3].as.u64_value = UINT64_C(0xfedcba9876543210);
  input[4].struct_size = sizeof(input[4]); input[4].type = HA_MODULE_VALUE_F64;
  input[4].as.f64_value = 3.25;
  input[5].struct_size = sizeof(input[5]); input[5].type = HA_MODULE_VALUE_UTF8;
  input[5].as.utf8.data = text; input[5].as.utf8.size = (uint32_t)(sizeof(text) - 1u);
  input[6].struct_size = sizeof(input[6]); input[6].type = HA_MODULE_VALUE_BYTES;
  input[6].as.bytes.data = bytes; input[6].as.bytes.size = sizeof(bytes);
  input[7].struct_size = (uint32_t)sizeof(input[7]); input[7].type = HA_MODULE_VALUE_HANDLE;
  input[7].as.handle = UINT64_C(0x123456789abcdef0);

  assert(ha_module_values_encode_v1(input, 8u, wire, sizeof(wire), &wire_size) == HA_OK);
  assert(ha_module_values_decode_v1(wire, wire_size, output, 8u, &output_count) == HA_OK);
  assert(output_count == 8u);
  assert(output[0].type == HA_MODULE_VALUE_NULL);
  assert(output[1].as.boolean_value == 1u);
  assert(output[2].as.i64_value == input[2].as.i64_value);
  assert(output[3].as.u64_value == input[3].as.u64_value);
  assert(output[4].as.f64_value == input[4].as.f64_value);
  assert(output[5].as.utf8.size == input[5].as.utf8.size);
  assert(memcmp(output[5].as.utf8.data, text, sizeof(text) - 1u) == 0);
  assert(output[6].as.bytes.size == sizeof(bytes));
  assert(memcmp(output[6].as.bytes.data, bytes, sizeof(bytes)) == 0);
  assert(output[7].as.handle == input[7].as.handle);

  assert(ha_module_values_decode_v1(wire, wire_size - 1u, output, 8u,
                                    &output_count) == HA_ERR_INVALID_ARGUMENT);
  assert(ha_module_values_decode_v1(wire, wire_size, output, 1u,
                                    &output_count) == HA_ERR_LIMIT);
  wire[7] = 2u;
  assert(ha_module_values_decode_v1(wire, wire_size, output, 8u,
                                    &output_count) == HA_ERR_INVALID_ARGUMENT);
  wire[7] = 1u;
  wire[57] = 0xc0u;
  wire[58] = 0xafu;
  assert(ha_module_values_decode_v1(wire, wire_size, output, 8u,
                                    &output_count) == HA_ERR_INVALID_ARGUMENT);
  memcpy(wire + 57u, text, sizeof(text) - 1u);
  input[1].as.boolean_value = 2u;
  assert(ha_module_values_encode_v1(input, 8u, wire, sizeof(wire),
                                    &wire_size) == HA_ERR_INVALID_ARGUMENT);
  input[1].as.boolean_value = 1u;
  input[5].as.utf8.data = "\xc0\xaf";
  input[5].as.utf8.size = 2u;
  assert(ha_module_values_encode_v1(input, 7u, wire, sizeof(wire),
                                    &wire_size) == HA_ERR_INVALID_ARGUMENT);
  input[5].as.utf8.data = (const char *)oversized;
  input[5].as.utf8.size = HA_MODULE_VALUE_MAX_PAYLOAD + 1u;
  assert(ha_module_values_encode_v1(input, 7u, wire, sizeof(wire),
                                    &wire_size) == HA_ERR_LIMIT);
  return 0;
}
