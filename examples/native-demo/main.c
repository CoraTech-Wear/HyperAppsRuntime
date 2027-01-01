#include "hyperapps/native_sdk.h"

#include <stdio.h>

int main(int argc, char **argv) {
  (void)argc;
  (void)argv;
  if (ha_native_sdk_log("demo.app", "demo.native", 0,
                        "native demo started") != HA_OK)
    return 1;
  (void)puts("Cora Native demo started");
  if (ha_native_sdk_log("demo.app", "demo.native", 0,
                        "native demo stopped") != HA_OK)
    return 1;
  return 0;
}
