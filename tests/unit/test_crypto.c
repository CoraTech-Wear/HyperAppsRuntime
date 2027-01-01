#include "hyperapps/runtime_crypto.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(void) {
  static const uint8_t empty_sha[32] = {
    0xe3u,0xb0u,0xc4u,0x42u,0x98u,0xfcu,0x1cu,0x14u,
    0x9au,0xfbu,0xf4u,0xc8u,0x99u,0x6fu,0xb9u,0x24u,
    0x27u,0xaeu,0x41u,0xe4u,0x64u,0x9bu,0x93u,0x4cu,
    0xa4u,0x95u,0x99u,0x1bu,0x78u,0x52u,0xb8u,0x55u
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
