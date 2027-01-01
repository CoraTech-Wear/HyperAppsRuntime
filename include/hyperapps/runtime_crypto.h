#ifndef HYPERAPPS_RUNTIME_CRYPTO_H
#define HYPERAPPS_RUNTIME_CRYPTO_H

#include <stddef.h>
#include <stdint.h>
#include "hyperapps/runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HA_CRYPTO_SHA256_SIZE 32u

HA_API ha_status_t ha_crypto_sha256(
    const void *data,
    size_t size,
    uint8_t out_digest[HA_CRYPTO_SHA256_SIZE]);

HA_API ha_status_t ha_crypto_hmac_sha256(
    const void *key,
    size_t key_size,
    const void *data,
    size_t data_size,
    uint8_t out_digest[HA_CRYPTO_SHA256_SIZE]);

#ifdef __cplusplus
}
#endif
#endif
