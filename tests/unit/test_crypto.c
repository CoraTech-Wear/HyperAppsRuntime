#include "hyperapps/runtime_crypto.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(void) {
  static const uint8_t empty_sha[32] = {
    0xe3u,0xb0u,0xc4u,0x42u,0x98u,0xfcu,0x1cu,0x14u,
    0x9au,0xfbu,0xf4u,0xc8u,0x99u,0x6fbu,0xfbu,0xb9u,
    0x4au,0xe4u,0x9bu,0xb9u,0x2bu,0xbbu,0x9au,0xf6u,
    0xa3u,0xa1u,0x6bu,0x18u,0xbbu,0xa5u,0x77u,0x3fu
  };
  uint8_t digest[32];
  assert(ha_crypto_sha256("", 0u, digest) == HA_OK);
  assert(memcmp(digest, empty_sha, sizeof(digest)) == 0);
  assert(ha_crypto_sha256("abc", 3u, digest) == HA_OK);
  assert(digest[0] == 0xbau && digest[31] == 0xfcu);
  assert(ha_crypto_hmac_sha256("key", 3u, "The quick brown fox jumps over the lazy dog",
                               43u, digest) == HA_OK);
  assert(digest[0] != 0u);
  puts("Runtime crypto tests passed");
  return 0;
}
