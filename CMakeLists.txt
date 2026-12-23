cmake_minimum_required(VERSION 3.30)
project(Monilux VERSION 0.1.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/W4;/WX;/utf-8;/permissive->")
add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)

add_library(monilux_core STATIC
    src/core/flyout_layout.cpp
    src/core/key_binding.cpp
    src/core/schedule.cpp
    src/core/sun.cpp
    src/core/monitor_labels.cpp
    src/core/refresh_gate.cpp
    src/core/settings.cpp
    src/core/tray_style.cpp
    src/core/tween.cpp
    src/core/vcp.cpp
    src/core/worker.cpp)
target_include_directories(monilux_core PUBLIC src)

# Tray icons are drawn by the build, so that no generated files are kept in git.
set(GENERATED_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated)
add_custom_command(
    OUTPUT ${GENERATED_DIR}/tray-icons.rc
    COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File ${CMAKE_CURRENT_SOURCE_DIR}/tools/make-icon.ps1
            -TrayOut ${GENERATED_DIR}
    DEPENDS tools/make-icon.ps1
    COMMENT "Drawing tray icons"
    VERBATIM)
set_source_files_properties(res/monilux.rc PROPERTIES OBJECT_DEPENDS ${GENERATED_DIR}/tray-icons.rc)

add_executable(Monilux WIN32
    ${GENERATED_DIR}/tray-icons.rc
    src/app/controller.cpp
    src/app/controller_events.cpp
    src/app/keys.cpp
    src/platform/location.cpp
    src/app/main.cpp
    src/app/monitor_service.cpp
    src/app/tray.cpp
    src/app/tray_icons.cpp
    src/app/tray_wheel.cpp
    src/platform/ddc.cpp
    src/platform/displays.cpp
    src/platform/panel.cpp
    src/platform/system.cpp
    src/ui/flyout.cpp
    res/monilux.rc
    res/monilux.manifest)
set_source_files_properties(${GENERATED_DIR}/tray-icons.rc PROPERTIES HEADER_FILE_ONLY ON)
target_include_directories(Monilux PRIVATE ${GENERATED_DIR})
target_link_libraries(Monilux PRIVATE monilux_core comctl32 comsuppw d2d1 dwmapi dwrite dxva2 hid ole32 oleaut32 shcore shell32 wbemuuid windowsapp wtsapi32)
target_link_options(Monilux PRIVATE "$<$<CONFIG:Release>:/OPT:REF;/OPT:ICF>")

enable_testing()
add_executable(monilux_tests
    tests/test_main.cpp
    tests/test_flyout_layout.cpp
    tests/test_key_binding.cpp
    tests/test_schedule.cpp
    tests/test_sun.cpp
    tests/test_monitor_labels.cpp
    tests/test_refresh_gate.cpp
    tests/test_settings.cpp
    tests/test_tray_style.cpp
    tests/test_tween.cpp
    tests/test_vcp.cpp
    tests/test_worker.cpp)
target_link_libraries(monilux_tests PRIVATE monilux_core)
target_include_directories(monilux_tests SYSTEM PRIVATE third_party/doctest)
add_test(NAME unit COMMAND monilux_tests)
