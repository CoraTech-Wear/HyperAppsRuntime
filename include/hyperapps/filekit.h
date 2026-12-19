#ifndef HYPERAPPS_FILEKIT_H
#define HYPERAPPS_FILEKIT_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/client.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HA_FILEKIT_PATH_MAX 1024u
#define HA_FILEKIT_DEFAULT_PAGE_SIZE 64u
#define HA_FILEKIT_MAX_PAGE_SIZE 256u

/* Open flags are SDK-defined and are translated by the Runtime service. */
enum {
  HA_FILEKIT_OPEN_READ = 0x01u,
  HA_FILEKIT_OPEN_WRITE = 0x02u,
  HA_FILEKIT_OPEN_CREATE = 0x04u,
  HA_FILEKIT_OPEN_TRUNCATE = 0x08u
};

/*
 * FileKit is an asynchronous SDK facade over the Runtime filesystem service.
 * Paths are app-relative UTF-8 paths; absolute paths and "."/".." segments
 * are rejected before transmission. The Runtime must independently enforce
 * the authenticated app's root and permissions.
 *
 * Completion JSON is borrowed for the duration of the callback. The caller
 * must parse/copy it before returning. All callbacks run on the HA client
 * owner thread.
 */
HA_API ha_status_t ha_filekit_stat(ha_client_t *client,
                                   const char *path,
                                   ha_client_response_fn callback,
                                   void *user_data,
                                   uint64_t *out_request_id);

HA_API ha_status_t ha_filekit_list(ha_client_t *client,
                                   const char *path,
                                   uint32_t offset,
                                   uint32_t limit,
                                   ha_client_response_fn callback,
                                   void *user_data,
                                   uint64_t *out_request_id);

HA_API ha_status_t ha_filekit_mkdir(ha_client_t *client,
                                    const char *path,
                                    uint32_t mode,
                                    ha_client_response_fn callback,
                                    void *user_data,
                                    uint64_t *out_request_id);

HA_API ha_status_t ha_filekit_remove(ha_client_t *client,
                                     const char *path,
                                     ha_client_response_fn callback,
                                     void *user_data,
                                     uint64_t *out_request_id);

HA_API ha_status_t ha_filekit_open(ha_client_t *client,
                                   const char *path,
                                   uint32_t flags,
                                   uint32_t mode,
                                   ha_client_response_fn callback,
                                   void *user_data,
                                   uint64_t *out_request_id);

HA_API ha_status_t ha_filekit_close(ha_client_t *client,
                                    uint64_t file_handle,
                                    ha_client_response_fn callback,
                                    void *user_data,
                                    uint64_t *out_request_id);

#ifdef __cplusplus
}
#endif
#endif
