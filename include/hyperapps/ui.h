#ifndef HYPERAPPS_UI_H
#define HYPERAPPS_UI_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * HyperApps UI Extension ABI v1.
 *
 * This is a stable, LVGL-independent boundary. Handles are opaque 64-bit
 * values; callers must not dereference them. The Runtime supplies the client
 * context after authenticating the installed application. Applications must
 * never provide an authoritative app identity themselves.
 */

#define HA_UI_ABI_VERSION_1 1u
#define HA_UI_ABI_V1_SYMBOL "ha_ui_extension_get_api_v1"

typedef uint64_t ha_ui_handle_t;
typedef uint64_t ha_ui_request_id_t;

typedef struct ha_ui_client ha_ui_client_t;

typedef enum ha_ui_status {
    HA_UI_OK = 0,
    HA_UI_PENDING = 1,
    HA_UI_E_INVALID_ARGUMENT = -1,
    HA_UI_E_ABI_MISMATCH = -2,
    HA_UI_E_UNAVAILABLE = -3,
    HA_UI_E_PERMISSION_DENIED = -4,
    HA_UI_E_STALE_HANDLE = -5,
    HA_UI_E_QUEUE_FULL = -6,
    HA_UI_E_INTERNAL = -7
} ha_ui_status_t;

typedef enum ha_ui_object_type {
    HA_UI_OBJECT_SCREEN = 1,
    HA_UI_OBJECT_CONTAINER = 2,
    HA_UI_OBJECT_LABEL = 3,
    HA_UI_OBJECT_BUTTON = 4,
    HA_UI_OBJECT_IMAGE = 5
} ha_ui_object_type_t;

typedef enum ha_ui_event_type {
    HA_UI_EVENT_CLICKED = 1,
    HA_UI_EVENT_VALUE_CHANGED = 2,
    HA_UI_EVENT_READY = 3,
    HA_UI_EVENT_DELETED = 4,
    HA_UI_EVENT_ERROR = 5
} ha_ui_event_type_t;

typedef struct ha_ui_event {
    uint32_t struct_size;
    uint32_t type;
    ha_ui_handle_t target;
    ha_ui_request_id_t request_id;
    int32_t status;
    int32_t value_i32;
    /* UTF-8 event payload, valid only during the event callback. */
    const char *text;
    uint32_t text_size;
} ha_ui_event_t;

/* Called on the requesting client's dispatch context, never on LVGL's UI thread. */
typedef void (*ha_ui_event_callback_t)(void *user_data,
                                       const ha_ui_event_t *event);

typedef struct ha_ui_extension_info {
    uint32_t struct_size;
    uint32_t abi_version;
    uint32_t lvgl_major;
    uint32_t lvgl_minor;
    uint64_t capabilities;
    uint32_t max_pending_requests;
    uint32_t reserved;
} ha_ui_extension_info_t;

typedef struct ha_ui_api_v1 {
    uint32_t struct_size;
    uint32_t abi_version;

    /* Runtime-owned client contexts are created after session authorization. */
    ha_ui_status_t (*client_set_event_callback)(
        ha_ui_client_t *client, ha_ui_event_callback_t callback, void *user_data);

    /* All mutating calls enqueue work to the single UI-owner thread. */
    ha_ui_status_t (*object_create)(
        ha_ui_client_t *client, ha_ui_object_type_t type,
        ha_ui_handle_t parent, ha_ui_handle_t *out_handle,
        ha_ui_request_id_t *out_request);
    ha_ui_status_t (*object_set_text)(
        ha_ui_client_t *client, ha_ui_handle_t object,
        const char *utf8, uint32_t utf8_size,
        ha_ui_request_id_t *out_request);
    ha_ui_status_t (*object_set_position)(
        ha_ui_client_t *client, ha_ui_handle_t object,
        int32_t x, int32_t y, ha_ui_request_id_t *out_request);
    ha_ui_status_t (*object_set_size)(
        ha_ui_client_t *client, ha_ui_handle_t object,
        uint32_t width, uint32_t height, ha_ui_request_id_t *out_request);
    ha_ui_status_t (*object_delete)(
        ha_ui_client_t *client, ha_ui_handle_t object,
        ha_ui_request_id_t *out_request);

    /* Detaches callbacks and invalidates all handles owned by this client. */
    ha_ui_status_t (*client_close)(ha_ui_client_t *client);
} ha_ui_api_v1_t;

/* Extension entry point. Returns NULL when ABI v1 is unsupported. */
typedef const ha_ui_api_v1_t *(*ha_ui_extension_get_api_v1_fn)(
    uint32_t requested_abi, ha_ui_extension_info_t *out_info);

#ifdef __cplusplus
}
#endif

#endif /* HYPERAPPS_UI_H */
