cmake_minimum_required(VERSION 3.16)
project(HyperAppsRuntime VERSION 0.1.0 LANGUAGES C)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(HA_BUILD_TESTS "Build Runtime Core tests" ON)
option(HA_BUILD_SHARED "Build shared Runtime Core library" OFF)
option(HA_ENABLE_JS_ENGINE "Enable optional JS engine backend" OFF)
option(HA_ENABLE_IPC "Enable IPC protocol and transport" OFF)
option(HA_ENABLE_NETWORK "Enable network service" OFF)
option(HA_ENABLE_FILESYSTEM "Enable filesystem service" OFF)
option(HA_ENABLE_WORKER_POOL "Enable worker pool" OFF)
option(HA_ENABLE_PROCESS_MANAGER "Enable daemon process manager" OFF)
option(HA_ENABLE_DYNAMIC_MODULES "Enable dynamic native modules" OFF)
option(HA_ENABLE_UNIX_SOCKET "Enable Linux Unix Domain Socket transport adapter" OFF)
option(HA_BUILD_DAEMON "Build the Linux Runtime Daemon executable" OFF)
option(HA_BUILD_NATIVE_EXAMPLE "Build the Native SDK example application" OFF)

if(HA_BUILD_DAEMON AND NOT HA_ENABLE_UNIX_SOCKET)
  message(FATAL_ERROR "HA_BUILD_DAEMON requires HA_ENABLE_UNIX_SOCKET=ON")
endif()

set(HA_CORE_SOURCES
  src/core/runtime.c
  src/core/app_registry.c
  src/core/app_registry_loader.c
  src/core/launch_registry.c
  src/core/native_har.c
  src/ipc/broker_control.c
  src/ipc/module_abi.c
  src/ipc/module_codec.c
  src/ipc/module_envelope.c
  src/ipc/module_haip_adapter.c
  src/service/service.c
  src/service/router.c
  src/service/policy.c
  src/service/storage.c
  src/service/logging.c
  src/service/crypto.c
  src/service/net.c
  src/client/client.c
  src/bridge/miniapp_bridge.c
  src/kits/filekit.c
  src/ipc/haip.c
  src/ipc/haip_message.c
  src/ipc/haip_session.c
  src/ipc/module_router.c
  src/ipc/module_pending.c
  src/sdk/native_sdk.c
)

if(HA_ENABLE_PROCESS_MANAGER AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR "HA_ENABLE_PROCESS_MANAGER is currently supported only on Linux")
endif()

if(HA_ENABLE_PROCESS_MANAGER)
  list(APPEND HA_CORE_SOURCES
    src/platform/linux/process_supervisor.c
  )
endif()
if(HA_ENABLE_PROCESS_MANAGER OR HA_BUILD_DAEMON)
  list(APPEND HA_CORE_SOURCES
    src/platform/linux/secure_random.c
  )
endif()

if(HA_ENABLE_UNIX_SOCKET)
  if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "HA_ENABLE_UNIX_SOCKET is currently supported only on Linux")
  endif()
  list(APPEND HA_CORE_SOURCES
    src/platform/linux/haip_unix.c
    src/platform/linux/haip_unix_server.c
    src/platform/linux/haip_connection_manager.c
    src/platform/linux/launch_broker_linux.c
  )
endif()

if(HA_BUILD_SHARED)
  add_library(hyperapps_runtime SHARED ${HA_CORE_SOURCES})
  target_compile_definitions(hyperapps_runtime PRIVATE HA_BUILD_SHARED hyperapps_runtime_EXPORTS)
else()
  add_library(hyperapps_runtime STATIC ${HA_CORE_SOURCES})
endif()
add_library(HyperAppsRuntime::Core ALIAS hyperapps_runtime)
target_include_directories(hyperapps_runtime PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_compile_definitions(hyperapps_runtime PUBLIC
  HA_ENABLE_JS_ENGINE=$<BOOL:${HA_ENABLE_JS_ENGINE}>
  HA_ENABLE_IPC=$<BOOL:${HA_ENABLE_IPC}>
  HA_ENABLE_NETWORK=$<BOOL:${HA_ENABLE_NETWORK}>
  HA_ENABLE_FILESYSTEM=$<BOOL:${HA_ENABLE_FILESYSTEM}>
  HA_ENABLE_WORKER_POOL=$<BOOL:${HA_ENABLE_WORKER_POOL}>
  HA_ENABLE_PROCESS_MANAGER=$<BOOL:${HA_ENABLE_PROCESS_MANAGER}>
  HA_ENABLE_DYNAMIC_MODULES=$<BOOL:${HA_ENABLE_DYNAMIC_MODULES}>)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(hyperapps_runtime PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes -Wmissing-prototypes)
endif()
if(HA_BUILD_DAEMON)
  if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "HA_BUILD_DAEMON is currently supported only on Linux")
  endif()
  add_executable(hyperapps-runtime src/daemon/main.c)
  target_link_libraries(hyperapps-runtime PRIVATE HyperAppsRuntime::Core)
  if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(hyperapps-runtime PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes -Wmissing-prototypes)
  endif()
endif()
if(HA_BUILD_NATIVE_EXAMPLE)
  add_executable(cora-native-demo examples/native-demo/main.c)
  target_link_libraries(cora-native-demo PRIVATE HyperAppsRuntime::Core)
  if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(cora-native-demo PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  endif()
endif()
if(HA_BUILD_TESTS)
  enable_testing()
  add_executable(ha_module_abi_tests tests/unit/test_module_abi.c)
  target_include_directories(ha_module_abi_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
  target_link_libraries(ha_module_abi_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-module-abi COMMAND ha_module_abi_tests)
  add_executable(ha_module_codec_tests tests/unit/test_module_codec.c)
  target_link_libraries(ha_module_codec_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-module-codec COMMAND ha_module_codec_tests)
  add_executable(ha_module_envelope_tests tests/unit/test_module_envelope.c)
  target_link_libraries(ha_module_envelope_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-module-envelope COMMAND ha_module_envelope_tests)
  add_executable(ha_module_haip_adapter_tests tests/unit/test_module_haip_adapter.c)
  target_link_libraries(ha_module_haip_adapter_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-module-haip-adapter COMMAND ha_module_haip_adapter_tests)
  add_executable(ha_module_router_tests tests/unit/test_module_router.c)
  target_link_libraries(ha_module_router_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-module-router COMMAND ha_module_router_tests)
  add_executable(ha_module_pending_tests tests/unit/test_module_pending.c)
  target_link_libraries(ha_module_pending_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-module-pending COMMAND ha_module_pending_tests)
  add_executable(ha_ui_abi_tests tests/unit/test_ui_abi.c)
  target_include_directories(ha_ui_abi_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
  add_test(NAME runtime-ui-abi COMMAND ha_ui_abi_tests)
  add_executable(ha_broker_control_tests tests/unit/test_broker_control.c)
  target_link_libraries(ha_broker_control_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-broker-control COMMAND ha_broker_control_tests)
  add_executable(ha_launch_registry_tests tests/unit/test_launch_registry.c)
  target_link_libraries(ha_launch_registry_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-launch-registry COMMAND ha_launch_registry_tests)
  add_executable(ha_native_har_tests tests/unit/test_native_har.c)
  target_link_libraries(ha_native_har_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-native-har COMMAND ha_native_har_tests)
  add_executable(ha_app_registry_tests tests/unit/test_app_registry.c)
  target_link_libraries(ha_app_registry_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-app-registry COMMAND ha_app_registry_tests)
  add_executable(ha_app_registry_loader_tests tests/unit/test_app_registry_loader.c)
  target_link_libraries(ha_app_registry_loader_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-app-registry-loader COMMAND ha_app_registry_loader_tests)
  add_executable(ha_runtime_tests tests/unit/test_runtime.c)
  target_link_libraries(ha_runtime_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-core COMMAND ha_runtime_tests)
  add_executable(ha_service_tests tests/unit/test_service.c)
  target_link_libraries(ha_service_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-service COMMAND ha_service_tests)
  add_executable(ha_router_tests tests/unit/test_router.c)
  target_link_libraries(ha_router_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-router COMMAND ha_router_tests)
  add_executable(ha_service_policy_tests tests/unit/test_service_policy.c)
  target_link_libraries(ha_service_policy_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-service-policy COMMAND ha_service_policy_tests)
  if(HA_ENABLE_PROCESS_MANAGER)
    add_executable(ha_secure_random_tests tests/unit/test_secure_random.c)
    target_link_libraries(ha_secure_random_tests PRIVATE HyperAppsRuntime::Core)
    add_test(NAME runtime-secure-random COMMAND ha_secure_random_tests)
    add_executable(ha_process_supervisor_tests tests/unit/test_process_supervisor.c)
    target_link_libraries(ha_process_supervisor_tests PRIVATE HyperAppsRuntime::Core)
    add_test(NAME runtime-process-supervisor COMMAND ha_process_supervisor_tests)
  endif()
  add_executable(ha_filekit_tests tests/unit/test_filekit.c)
  target_link_libraries(ha_filekit_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-filekit COMMAND ha_filekit_tests)
  add_executable(ha_storage_tests tests/unit/test_storage.c)
  target_link_libraries(ha_storage_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-storage COMMAND ha_storage_tests)
  add_executable(ha_logging_tests tests/unit/test_logging.c)
  target_link_libraries(ha_logging_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-logging COMMAND ha_logging_tests)
  add_executable(ha_crypto_tests tests/unit/test_crypto.c)
  target_link_libraries(ha_crypto_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-crypto COMMAND ha_crypto_tests)
  add_executable(ha_net_tests tests/unit/test_net.c)
  target_link_libraries(ha_net_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-net COMMAND ha_net_tests)
  add_executable(ha_client_tests tests/unit/test_client.c)
  target_link_libraries(ha_client_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-client COMMAND ha_client_tests)
  add_executable(ha_miniapp_bridge_tests tests/unit/test_miniapp_bridge.c)
  target_link_libraries(ha_miniapp_bridge_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-miniapp-bridge COMMAND ha_miniapp_bridge_tests)
  add_executable(ha_haip_message_tests tests/unit/test_haip_message.c)
  target_link_libraries(ha_haip_message_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-haip-message COMMAND ha_haip_message_tests)
  add_executable(ha_haip_session_tests tests/unit/test_haip_session.c)
  target_link_libraries(ha_haip_session_tests PRIVATE HyperAppsRuntime::Core)
  add_test(NAME runtime-haip-session COMMAND ha_haip_session_tests)
  if(HA_ENABLE_UNIX_SOCKET)
    add_executable(ha_haip_unix_tests tests/unit/test_haip_unix.c)
    target_link_libraries(ha_haip_unix_tests PRIVATE HyperAppsRuntime::Core)
    add_test(NAME runtime-haip-unix COMMAND ha_haip_unix_tests)
    add_executable(ha_haip_unix_server_tests tests/unit/test_haip_unix_server.c)
    add_executable(ha_haip_connection_manager_tests tests/unit/test_haip_connection_manager.c)
    target_link_libraries(ha_haip_unix_server_tests PRIVATE HyperAppsRuntime::Core)
    add_test(NAME runtime-haip-unix-server COMMAND ha_haip_unix_server_tests)
    target_link_libraries(ha_haip_connection_manager_tests PRIVATE HyperAppsRuntime::Core)
    add_test(NAME runtime-haip-connection-manager COMMAND ha_haip_connection_manager_tests)
    add_executable(ha_launch_broker_linux_tests tests/unit/test_launch_broker_linux.c)
    target_link_libraries(ha_launch_broker_linux_tests PRIVATE HyperAppsRuntime::Core)
    add_test(NAME runtime-launch-broker-linux COMMAND ha_launch_broker_linux_tests)
    if(HA_BUILD_DAEMON)
      add_executable(ha_daemon_integration_tests tests/integration/test_daemon.c)
      target_include_directories(ha_daemon_integration_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include)
      target_link_libraries(ha_daemon_integration_tests PRIVATE
        HyperAppsRuntime::Core)
      add_test(NAME runtime-daemon-lifecycle
        COMMAND ha_daemon_integration_tests $<TARGET_FILE:hyperapps-runtime>)
      set_tests_properties(runtime-daemon-lifecycle PROPERTIES TIMEOUT 10)
    endif()
  endif()
endif()
include(GNUInstallDirs)
if(HA_BUILD_DAEMON)
  install(TARGETS hyperapps-runtime RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
install(TARGETS hyperapps_runtime EXPORT HyperAppsRuntimeTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
