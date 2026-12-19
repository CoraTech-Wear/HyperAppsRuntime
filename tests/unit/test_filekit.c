#include "hyperapps/filekit.h"
#include <assert.h>
#include <string.h>

typedef struct capture {
  char service[64], method[32], params[2048];
} capture_t;

static ha_status_t capture_send(void *user_data, uint64_t request_id,
                               const char *service, const char *method,
                               const char *params, size_t params_size) {
  capture_t *capture = (capture_t *)user_data;
  (void)request_id;
  assert(strlen(service) < sizeof(capture->service));
  assert(strlen(method) < sizeof(capture->method));
  assert(params_size < sizeof(capture->params));
  (void)strcpy(capture->service, service);
  (void)strcpy(capture->method, method);
  (void)memcpy(capture->params, params, params_size);
  capture->params[params_size] = '\0';
  return HA_OK;
}

static void on_response(void *user_data, uint64_t request_id,
                        ha_status_t status, const char *json, size_t size) {
  (void)user_data; (void)request_id; (void)status; (void)json; (void)size;
}

int main(void) {
  ha_client_config_t config = HA_CLIENT_CONFIG_INIT;
  ha_client_t *client = NULL;
  capture_t capture = {{0}, {0}, {0}};
  uint64_t request_id = 0u;
  config.transport_user_data = &capture;
  config.send_request = capture_send;
  assert(ha_client_create(&config, &client) == HA_OK);
  assert(ha_client_set_connected(client, 1) == HA_OK);
  assert(ha_filekit_stat(client, "books/a \"title\".epub",
                         on_response, NULL, &request_id) == HA_OK);
  assert(strcmp(capture.service, "runtime.files") == 0);
  assert(strcmp(capture.method, "stat") == 0);
  assert(strcmp(capture.params, "{\"path\":\"books/a \\\"title\\\".epub\"}") == 0);
  assert(ha_filekit_list(client, "books", 10u, 32u,
                         on_response, NULL, &request_id) == HA_OK);
  assert(strcmp(capture.method, "list") == 0);
  assert(strstr(capture.params, "\"offset\":10") != NULL);
  assert(strstr(capture.params, "\"limit\":32") != NULL);
  assert(ha_filekit_mkdir(client, "../escape", 0700u,
                          on_response, NULL, &request_id) == HA_ERR_INVALID_ARGUMENT);
  assert(ha_filekit_stat(client, "/etc/passwd",
                         on_response, NULL, &request_id) == HA_ERR_INVALID_ARGUMENT);
  assert(ha_filekit_stat(client, "books/../secret",
                         on_response, NULL, &request_id) == HA_ERR_INVALID_ARGUMENT);
  assert(ha_filekit_list(client, "books", 0u, 999u,
                         on_response, NULL, &request_id) == HA_ERR_INVALID_ARGUMENT);
  assert(ha_filekit_mkdir(client, "books/new", 0700u,
                          on_response, NULL, &request_id) == HA_OK);
  assert(strcmp(capture.method, "mkdir") == 0);
  assert(strstr(capture.params, "\"mode\":448") != NULL);
  ha_client_destroy(client);
  return 0;
}
