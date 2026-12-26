#include "hyperapps/secure_random.h"
#include <assert.h>
#include <stdint.h>
#include <string.h>
int main(void) {
  uint8_t bytes[32];
  size_t i;
  memset(bytes, 0, sizeof(bytes));
  assert(ha_secure_random_bytes(bytes, sizeof(bytes)) == HA_OK);
  for (i = 0u; i < sizeof(bytes); ++i) if (bytes[i] != 0u) break;
  assert(i != sizeof(bytes));
  assert(ha_secure_random_bytes(NULL, 1u) == HA_ERR_INVALID_ARGUMENT);
  assert(ha_secure_random_bytes(NULL, 0u) == HA_OK);
  return 0;
}
