cmake_minimum_required(VERSION 3.25)
project(DualAudioDevices VERSION 1.3.1 LANGUAGES CXX RC)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # no redistributable needed
add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
add_compile_options(/W4 /utf-8 /wd4201)

add_library(core STATIC src/bridge.cpp src/samples.cpp src/subdevice.cpp src/silent_device.cpp
  src/config.cpp src/driver.cpp src/panel.cpp src/tray.cpp)
target_include_directories(core PUBLIC src third_party/asio)
target_link_libraries(core PUBLIC ole32 advapi32 shell32 user32 gdi32 comctl32 cfgmgr32)

add_executable(probe tools/probe.cpp)
target_link_libraries(probe core)

add_library(DualAudioDevices SHARED src/dllmain.cpp src/exports.def src/version.rc)
target_link_libraries(DualAudioDevices core)

add_executable(Dualito WIN32 tools/configure.cpp src/version.rc)
target_link_libraries(Dualito core)

add_executable(bridge_test tests/bridge_test.cpp)
target_link_libraries(bridge_test core)

add_executable(system_test tests/system_test.cpp)
target_link_libraries(system_test core)
add_dependencies(system_test DualAudioDevices Dualito)

add_executable(live_test tools/live_test.cpp)
target_include_directories(live_test PRIVATE tests)
target_link_libraries(live_test core)
add_dependencies(live_test DualAudioDevices)

add_executable(jitter tools/jitter.cpp)
target_link_libraries(jitter core)

add_executable(loopback_test tools/loopback_test.cpp)
target_include_directories(loopback_test PRIVATE tests)
target_link_libraries(loopback_test core)
add_dependencies(loopback_test DualAudioDevices)
