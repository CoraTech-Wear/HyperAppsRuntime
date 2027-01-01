# E7Pro / RV1106G3 Buildroot uClibc toolchain.
#
# HA_E7PRO_CC and HA_E7PRO_SYSROOT must resolve to the real vendor SDK.
# This file intentionally has no fallback generic glibc compiler.

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR armv7)

if(NOT DEFINED ENV{HA_E7PRO_CC} OR "$ENV{HA_E7PRO_CC}" STREQUAL "")
  message(FATAL_ERROR "HA_E7PRO_CC is required")
endif()
if(NOT DEFINED ENV{HA_E7PRO_SYSROOT} OR "$ENV{HA_E7PRO_SYSROOT}" STREQUAL "")
  message(FATAL_ERROR "HA_E7PRO_SYSROOT is required")
endif()

set(CMAKE_C_COMPILER "$ENV{HA_E7PRO_CC}" CACHE FILEPATH "E7Pro uClibc C compiler")
set(CMAKE_SYSROOT "$ENV{HA_E7PRO_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH "$ENV{HA_E7PRO_SYSROOT}")

set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(_ha_e7pro_flags "-march=armv7-a -mfloat-abi=hard -mfpu=vfpv4-d16")
set(CMAKE_C_FLAGS_INIT "${_ha_e7pro_flags}")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
