#include "hyperapps/haip_session.h"

#include <string.h>

static int valid_app_id(const char *value) {
  size_t i = 0u;
  if (value == NULL || value[0] == '\0') return 0;
  while (value[i] != '\0') {
    unsigned char ch = (unsigned char)value[i];
    if (i >= HAIP_APP_ID_MAX ||
        !((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
          (ch >= '0' && ch <= '9') || ch == '_' || ch == '-' || ch == '.')) {
      return 0;
    }
    i++;
  }
  return 1;
}

static int same_app_id(const char *a, const char *b) {
  size_t i = 0u;
  if (a == NULL || b == NULL) return 0;
  while (a[i] != '\0' && b[i] != '\0') {
    if (a[i] != b[i]) return 0;
    i++;
  }
  return a[i] == '\0' && b[i] == '\0';
}

void haip_session_init(haip_session_t *session) {
  if (session == NULL) return;
  memset(session, 0, sizeof(*session));
  session->state = HAIP_SESSION_WAIT_HELLO;
}

ha_status_t haip_session_accept_hello(haip_session_t *session,
                                      const haip_message_t *hello,
                                      const char *trusted_peer_app_id,
                                      uint64_t session_id,
                                      haip_message_t *welcome) {
  if (session == NULL || hello == NULL || trusted_peer_app_id == NULL ||
      welcome == NULL || session_id == 0u) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  if (session->state != HAIP_SESSION_WAIT_HELLO) return HA_ERR_BAD_STATE;
  if (hello->type != HAIP_MSG_HELLO ||
      !valid_app_id(hello->app_id) ||
      !valid_app_id(trusted_peer_app_id)) {
    return HA_ERR_INVALID_ARGUMENT;
  }
  if (!same_app_id(hello->app_id, trusted_peer_app_id)) return HA_ERR_PERMISSION;

  memset(welcome, 0, sizeof(*welcome));
  session->session_id = session_id;
  (void)strncpy(session->app_id, trusted_peer_app_id, HAIP_APP_ID_MAX);
  session->app_id[HAIP_APP_ID_MAX] = '\0';
  session->state = HAIP_SESSION_AUTHENTICATED;
  welcome->type = HAIP_MSG_WELCOME;
  welcome->session_id = session_id;
  return HA_OK;
}

ha_status_t haip_session_validate_message(const haip_session_t *session,
                                          const haip_message_t *message) {
  if (session == NULL || message == NULL) return HA_ERR_INVALID_ARGUMENT;
  if (session->state == HAIP_SESSION_CLOSED) return HA_ERR_DISCONNECTED;
  if (session->state != HAIP_SESSION_AUTHENTICATED) return HA_ERR_PERMISSION;
  if (message->type == HAIP_MSG_HELLO || message->session_id != session->session_id) {
    return HA_ERR_PERMISSION;
  }
  return HA_OK;
}

void haip_session_close(haip_session_t *session) {
  if (session == NULL) return;
  session->state = HAIP_SESSION_CLOSED;
  session->session_id = 0u;
  memset(session->app_id, 0, sizeof(session->app_id));
}
