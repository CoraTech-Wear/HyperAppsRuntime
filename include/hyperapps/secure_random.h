#ifndef HYPERAPPS_SECURE_RANDOM_H
#define HYPERAPPS_SECURE_RANDOM_H
#include <stddef.h>
#include <stdint.h>
#include "hyperapps/runtime.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Fills the entire buffer from the OS CSPRNG or fails closed. */
HA_API ha_status_t ha_secure_random_bytes(void *buffer, size_t length);
#ifdef __cplusplus
}
#endif
#endif
