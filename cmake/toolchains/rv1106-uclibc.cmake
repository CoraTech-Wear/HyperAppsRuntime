# RV1106 uClibc cross-toolchain template.
#
# Configure with explicit values from the vendor Buildroot SDK:
#   cmake -S . -B build/rv1106 \
#     -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/rv1106-uclibc.cmake \
#     -DHA_RV1106_CC=/absolute/path/to/sdk/bin/<target>-gcc \
#     -DHA_RV1106_SYSROOT=/absolute/path/to/sdk/sysroot
#
# Do not add guessed -march/-mfpu/-mfloat-abi flags here. The SDK compiler
# configuration must define the target ABI. If the SDK requires additional
# flags, pass only the vendor-documented flags through HA_RV1106_EXTRA_FLAGS.

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR arm)

if(NOT DEFINED HA_RV1106_CC OR HA_RV1106_CC STREQUAL "")
  message(FATAL_ERROR "Set HA_RV1106_CC to the RV1106 vendor SDK C compiler")
endif()

if(NOT DEFINED HA_RV1106_SYSROOT OR HA_RV1106_SYSROOT STREQUAL "")
  message(FATAL_ERROR "Set HA_RV1106_SYSROOT to the RV1106 vendor SDK sysroot")
endif()

if(NOT EXISTS "${HA_RV1106_CC}")
  message(FATAL_ERROR "HA_RV1106_CC does not exist: ${HA_RV1106_CC}")
endif()

if(NOT IS_DIRECTORY "${HA_RV1106_SYSROOT}")
  message(FATAL_ERROR "HA_RV1106_SYSROOT is not a directory: ${HA_RV1106_SYSROOT}")
endif()

set(CMAKE_C_COMPILER "${HA_RV1106_CC}")
set(CMAKE_SYSROOT "${HA_RV1106_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH "${HA_RV1106_SYSROOT}")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# Prevent CMake from silently resolving target dependencies from host paths.
set(CMAKE_FIND_USE_PACKAGE_REGISTRY FALSE)
set(CMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY FALSE)

if(DEFINED HA_RV1106_EXTRA_FLAGS AND NOT HA_RV1106_EXTRA_FLAGS STREQUAL "")
  separate_arguments(_ha_rv1106_extra_flags NATIVE_COMMAND "${HA_RV1106_EXTRA_FLAGS}")
  string(JOIN " " _ha_rv1106_extra_flags_string ${_ha_rv1106_extra_flags})
  set(CMAKE_C_FLAGS_INIT "${_ha_rv1106_extra_flags_string}")
endif()

message(STATUS "HyperApps RV1106 toolchain compiler: ${CMAKE_C_COMPILER}")
message(STATUS "HyperApps RV1106 sysroot: ${CMAKE_SYSROOT}")
