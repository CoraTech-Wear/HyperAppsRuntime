#ifndef HYPERAPPS_MODULE_HAIP_ADAPTER_H
#define HYPERAPPS_MODULE_HAIP_ADAPTER_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/haip_message.h"
#include "hyperapps/module_envelope.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Maps a validated Module Envelope v1 wire frame to the existing HAIP JSON
 * message model. data_json_storage holds a quoted Base64 JSON string.
 * The caller owns both output buffers.
 */
HA_API ha_status_t ha_module_haip_encode(
    const uint8_t *envelope_wire, size_t envelope_size, uint64_t session_id,
    const char *interface_id, const char *method_id,
    char *data_json_storage, size_t data_json_capacity,
    char *out_json, size_t out_capacity, size_t *out_size);

/*
 * Decodes a HAIP message's Base64 data field into caller-owned envelope
 * storage, validates the Module Envelope, and checks kind/request ID mapping.
 * For CALL/EVENT, interface_id and method_id are borrowed from the HAIP
 * message; for RESPONSE/CANCEL they are cleared.
 */
HA_API ha_status_t ha_module_haip_decode(
    const haip_message_t *message,
    uint8_t *envelope_storage, size_t envelope_capacity,
    ha_module_envelope_t *out_envelope);

#ifdef __cplusplus
}
#endif
#endif
