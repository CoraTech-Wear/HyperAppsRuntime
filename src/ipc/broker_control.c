#include "hyperapps/broker_control.h"

#include <string.h>

static uint16_t read_be16(const uint8_t *p) {
  return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static uint32_t read_be32(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
         ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static int valid_app_id_byte(uint8_t value) {
  return (value >= (uint8_t)'A' && value <= (uint8_t)'Z') ||
         (value >= (uint8_t)'a' && value <= (uint8_t)'z') ||
         (value >= (uint8_t)'0' && value <= (uint8_t)'9') ||
         value == (uint8_t)'_' || value == (uint8_t)'.' ||
         value == (uint8_t)'-';
}

ha_status_t ha_broker_registration_decode(
    const void *record, size_t record_size,
    ha_broker_registration_t *out_registration) {
  const uint8_t *bytes = (const uint8_t *)record;
  ha_broker_registration_t decoded;
  uint16_t app_id_length;
  size_t i;
  uint8_t nonce_or = 0u;

  if (record == NULL || out_registration == NULL) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  if (record_size != HA_BROKER_REGISTER_RECORD_SIZE) return HA_ERR_INVALID_ARGUMENT;
  if (bytes[0] != (uint8_t)'H' || bytes[1] != (uint8_t)'A' ||
      bytes[2] != (uint8_t)'B' || bytes[3] != (uint8_t)'R' ||
      read_be16(bytes + 4u) != HA_BROKER_PROTOCOL_VERSION ||
      read_be16(bytes + 6u) != HA_BROKER_MSG_REGISTER_CHANNEL) {
    return HA_ERR_NOT_SUPPORTED;
  }
  app_id_length = read_be16(bytes + 8u);
  if (app_id_length == 0u || app_id_length > HA_BROKER_APP_ID_SIZE ||
      bytes[10] != 0u || bytes[11] != 0u) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  memset(&decoded, 0, sizeof(decoded));
  for (i = 0u; i < HA_BROKER_LAUNCH_NONCE_SIZE; ++i) {
    decoded.launch_nonce[i] = bytes[12u + i];
    nonce_or = (uint8_t)(nonce_or | decoded.launch_nonce[i]);
  }
  if (nonce_or == 0u) return HA_ERR_INVALID_ARGUMENT;
  decoded.child_pid = read_be32(bytes + 28u);
  if (decoded.child_pid == 0u) return HA_ERR_INVALID_ARGUMENT;
  for (i = 0u; i < (size_t)app_id_length; ++i) {
    if (!valid_app_id_byte(bytes[32u + i])) return HA_ERR_INVALID_ARGUMENT;
    decoded.app_id[i] = (char)bytes[32u + i];
  }
  for (i = (size_t)app_id_length; i < HA_BROKER_APP_ID_SIZE; ++i) {
    if (bytes[32u + i] != 0u) return HA_ERR_INVALID_ARGUMENT;
  }
  decoded.app_id[app_id_length] = '\0';
  *out_registration = decoded;
  return HA_OK;
}
