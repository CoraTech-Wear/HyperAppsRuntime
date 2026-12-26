#include "hyperapps/broker_control.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void put_be16(uint8_t *p, uint16_t value) {
  p[0] = (uint8_t)(value >> 8);
  p[1] = (uint8_t)value;
}

static void put_be32(uint8_t *p, uint32_t value) {
  p[0] = (uint8_t)(value >> 24);
  p[1] = (uint8_t)(value >> 16);
  p[2] = (uint8_t)(value >> 8);
  p[3] = (uint8_t)value;
}

static void make_record(uint8_t record[HA_BROKER_REGISTER_RECORD_SIZE]) {
  memset(record, 0, HA_BROKER_REGISTER_RECORD_SIZE);
  memcpy(record, "HABR", 4u);
  put_be16(record + 4u, HA_BROKER_PROTOCOL_VERSION);
  put_be16(record + 6u, HA_BROKER_MSG_REGISTER_CHANNEL);
  put_be16(record + 8u, 10u);
  record[12] = 1u;
  put_be32(record + 28u, 1234u);
  memcpy(record + 32u, "reader.app", 10u);
}

int main(void) {
  uint8_t record[HA_BROKER_REGISTER_RECORD_SIZE];
  ha_broker_registration_t decoded;
  make_record(record);
  assert(ha_broker_registration_decode(record, sizeof(record), &decoded) == HA_OK);
  assert(strcmp(decoded.app_id, "reader.app") == 0);
  assert(decoded.child_pid == 1234u);
  assert(decoded.launch_nonce[0] == 1u);

  assert(ha_broker_registration_decode(record, sizeof(record) - 1u, &decoded) ==
         HA_ERR_INVALID_ARGUMENT);
  record[10] = 1u;
  assert(ha_broker_registration_decode(record, sizeof(record), &decoded) ==
         HA_ERR_INVALID_ARGUMENT);
  make_record(record);
  record[12] = 0u;
  assert(ha_broker_registration_decode(record, sizeof(record), &decoded) ==
         HA_ERR_INVALID_ARGUMENT);
  make_record(record);
  record[32] = (uint8_t)'/';
  assert(ha_broker_registration_decode(record, sizeof(record), &decoded) ==
         HA_ERR_INVALID_ARGUMENT);
  make_record(record);
  record[42] = 1u;
  assert(ha_broker_registration_decode(record, sizeof(record), &decoded) ==
         HA_ERR_INVALID_ARGUMENT);
  make_record(record);
  put_be32(record + 28u, 0u);
  assert(ha_broker_registration_decode(record, sizeof(record), &decoded) ==
         HA_ERR_INVALID_ARGUMENT);
  assert(ha_broker_registration_decode(NULL, sizeof(record), &decoded) ==
         HA_ERR_INVALID_ARGUMENT);
  (void)puts("broker control protocol tests passed");
  return 0;
}
