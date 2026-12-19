# ARMv7 EABI5 hard-float toolchain for Linux / Buildroot targets.
#
# Usage:
#   HA_ARM_SYSROOT=/path/to/x5/sysroot \
#     cmake -S . -B build-x5-core \
#       -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/armv7-linux-gnueabihf.cmake
#
# Without HA_ARM_SYSROOT, the compiler's configured default sysroot is used.
# That mode verifies compiler/ELF ABI only; it does NOT prove compatibility
# with the X5 glibc 2.23 runtime.

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR armv7)

if(DEFINED ENV{HA_ARM_CC} AND NOT "$ENV{HA_ARM_CC}" STREQUAL "")
  set(CMAKE_C_COMPILER "$ENV{HA_ARM_CC}" CACHE FILEPATH "ARM hard-float C compiler")
else()
  set(CMAKE_C_COMPILER arm-linux-gnueabihf-gcc)
endif()

if(DEFINED ENV{HA_ARM_SYSROOT} AND NOT "$ENV{HA_ARM_SYSROOT}" STREQUAL "")
  set(CMAKE_SYSROOT "$ENV{HA_ARM_SYSROOT}")
  set(CMAKE_FIND_ROOT_PATH "$ENV{HA_ARM_SYSROOT}")
endif()

set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(_ha_armv7_abi_flags "-march=armv7-a -mfloat-abi=hard -mfpu=vfpv3-d16")
set(CMAKE_C_FLAGS_INIT "${_ha_armv7_abi_flags}")
set(CMAKE_EXE_LINKER_FLAGS_INIT "")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
