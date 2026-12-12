#ifndef HYPERAPPS_HAIP_MESSAGE_H
#define HYPERAPPS_HAIP_MESSAGE_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/haip.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HAIP_MESSAGE_VERSION 1u
#define HAIP_APP_ID_MAX 63u
#define HAIP_SERVICE_ID_MAX 63u
#define HAIP_METHOD_MAX 63u
#define HAIP_ERROR_CODE_MAX 31u
#define HAIP_ERROR_MESSAGE_MAX 127u
#define HAIP_JSON_MAX_DEPTH 16u

typedef enum haip_message_type {
  HAIP_MSG_HELLO = 1,
  HAIP_MSG_WELCOME = 2,
  HAIP_MSG_REQUEST = 3,
  HAIP_MSG_RESPONSE = 4,
  HAIP_MSG_CANCEL = 5,
  HAIP_MSG_EVENT = 6,
  HAIP_MSG_ERROR = 7,
  HAIP_MSG_PING = 8,
  HAIP_MSG_PONG = 9
} haip_message_type_t;

/* All strings are NUL-terminated. data_json is a borrowed complete JSON value. */
typedef struct haip_message {
  haip_message_type_t type;
  uint64_t request_id;
  uint64_t session_id;
  char app_id[HAIP_APP_ID_MAX + 1u];
  char service_id[HAIP_SERVICE_ID_MAX + 1u];
  char method[HAIP_METHOD_MAX + 1u];
  char error_code[HAIP_ERROR_CODE_MAX + 1u];
  char error_message[HAIP_ERROR_MESSAGE_MAX + 1u];
  const char *data_json;
  size_t data_json_size;
} haip_message_t;

/*
 * Encode one HAIP JSON envelope into caller storage.
 * No allocation is performed. out_size excludes a trailing NUL; a NUL is
 * written when capacity permits. String identifiers are restricted to
 * printable ASCII excluding JSON metacharacters.
 */
HA_API ha_status_t haip_message_encode(const haip_message_t *message,
                                       char *out_json,
                                       size_t capacity,
                                       size_t *out_size);

/*
 * Parse and validate one complete JSON envelope. data_json points into the
 * input buffer and remains borrowed from it. Unknown and duplicate fields,
 * malformed JSON, excess nesting, and invalid type-specific fields reject.
 */
HA_API ha_status_t haip_message_decode(const char *json,
                                       size_t json_size,
                                       haip_message_t *out_message);

#ifdef __cplusplus
}
#endif
#endif
