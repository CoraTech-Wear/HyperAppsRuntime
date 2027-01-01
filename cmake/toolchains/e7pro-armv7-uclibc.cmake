# E7Pro / RV1106G3 Buildroot uClibc toolchain.
#
# HA_E7PRO_CC may point to a Bootlin or vendor uClibc-ng compiler.
# This file intentionally has no fallback generic glibc compiler.

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR armv7)

if(NOT DEFINED ENV{HA_E7PRO_CC} OR "$ENV{HA_E7PRO_CC}" STREQUAL "")
  message(FATAL_ERROR "HA_E7PRO_CC is required")
endif()
set(CMAKE_C_COMPILER "$ENV{HA_E7PRO_CC}" CACHE FILEPATH "E7Pro uClibc C compiler")
if(DEFINED ENV{HA_E7PRO_SYSROOT} AND NOT "$ENV{HA_E7PRO_SYSROOT}" STREQUAL "")
  set(CMAKE_SYSROOT "$ENV{HA_E7PRO_SYSROOT}")
  set(CMAKE_FIND_ROOT_PATH "$ENV{HA_E7PRO_SYSROOT}")
endif()

set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(_ha_e7pro_flags "-march=armv7-a -mfpu=neon-vfpv4 -mfloat-abi=hard -mthumb")
set(CMAKE_C_FLAGS_INIT "${_ha_e7pro_flags}")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
