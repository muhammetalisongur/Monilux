cmake_minimum_required(VERSION 3.30)
project(Monilux VERSION 1.0.2 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/W4;/WX;/utf-8;/permissive->")
add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
    "$<$<COMPILE_LANGUAGE:CXX>:MONILUX_VERSION_W=L\"${PROJECT_VERSION}\">")

add_library(monilux_core STATIC
    src/core/features.cpp
    src/core/games.cpp
    src/core/percent.cpp
    src/core/shade.cpp
    src/core/ambient.cpp
    src/core/awake.cpp
    src/core/known_programs.cpp
    src/core/command.cpp
    src/core/reg_line.cpp
    src/core/transfer.cpp
    src/core/event_log.cpp
    src/core/flyout_layout.cpp
    src/core/i18n.cpp
    src/core/key_binding.cpp
    src/core/scenes.cpp
    src/core/schedule.cpp
    src/core/schedule_list.cpp
    src/core/sun.cpp
    src/core/text_edit.cpp
    src/core/monitor_prefs.cpp
    src/core/clock_schedule.cpp
    src/core/night_light.cpp
    src/core/profiles.cpp
    src/core/looks.cpp
    src/core/monitor_labels.cpp
    src/core/refresh_gate.cpp
    src/core/settings.cpp
    src/core/shortcuts.cpp
    src/core/tray_style.cpp
    src/core/tween.cpp
    src/core/vcp.cpp
    src/core/version.cpp
    src/core/wallpaper_state.cpp
    src/core/warmth.cpp
    src/core/welcome_scene.cpp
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
# Every file in lang/ becomes a resource: adding a language means adding one file.
file(GLOB LANGUAGE_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/lang/*.ini)
set(LANGUAGE_RC "")
foreach(language_file ${LANGUAGE_FILES})
    get_filename_component(tag ${language_file} NAME_WE)
    string(APPEND LANGUAGE_RC "${tag} LANGFILE \"${language_file}\"\n")
endforeach()
file(CONFIGURE OUTPUT ${GENERATED_DIR}/languages.rc CONTENT "${LANGUAGE_RC}" @ONLY)

set_source_files_properties(res/monilux.rc PROPERTIES OBJECT_DEPENDS ${GENERATED_DIR}/tray-icons.rc)
set_source_files_properties(${GENERATED_DIR}/languages.rc PROPERTIES OBJECT_DEPENDS "${LANGUAGE_FILES}")

# Everything but the resources and what only one of the two programs does.
add_library(monilux_app OBJECT
    src/app/controller.cpp
    src/app/controller_events.cpp
    src/app/controller_theme.cpp
    src/app/controller_wallpaper.cpp
    src/app/controller_looks.cpp
    src/app/controller_profiles.cpp
    src/app/controller_programs.cpp
    src/app/controller_schedule.cpp
    src/app/controller_about.cpp
    src/app/controller_idle.cpp
    src/app/controller_focus.cpp
    src/app/controller_features.cpp
    src/app/controller_dimming.cpp
    src/app/controller_ambient.cpp
    src/app/controller_awake.cpp
    src/platform/light_sensor.cpp
    src/app/controller_commands.cpp
    src/app/controller_transfer.cpp
    src/app/controller_warmth.cpp
    src/app/controller_diagnostics.cpp
    src/app/command_client.cpp
    src/platform/files.cpp
    src/app/controller_factory.cpp
    src/app/controller_group.cpp
    src/app/controller_match.cpp
    src/app/controller_present.cpp
    src/app/controller_attached.cpp
    src/app/controller_keys.cpp
    src/platform/appearance.cpp
    src/platform/looks.cpp
    src/platform/programs.cpp
    src/platform/cleaning.cpp
    src/app/key_names.cpp
    src/app/language.cpp
    src/app/settings_pages.cpp
    src/platform/geocode.cpp
    src/platform/http.cpp
    src/ui/canvas.cpp
    src/ui/level_drawing.cpp
    src/ui/accessibility.cpp
    src/ui/settings_access.cpp
    src/ui/settings_question.cpp
    src/ui/settings_window.cpp
    src/app/keys.cpp
    src/platform/links.cpp
    src/platform/location.cpp
    src/platform/package.cpp
    src/app/main.cpp
    src/app/monitor_service.cpp
    src/app/tray.cpp
    src/app/tray_icons.cpp
    src/app/tray_wheel.cpp
    src/platform/ddc.cpp
    src/platform/displays.cpp
    src/ui/identify.cpp
    src/ui/shades.cpp
    src/ui/tray_tip.cpp
    src/platform/panel.cpp
    src/platform/sound.cpp
    src/platform/sound_share.cpp
    src/platform/sound_watch.cpp
    src/platform/system.cpp
    src/ui/flyout.cpp
    src/ui/welcome_window.cpp)
set_source_files_properties(${GENERATED_DIR}/tray-icons.rc PROPERTIES HEADER_FILE_ONLY ON)
# Drawn once, before the programs: built in parallel, each would draw them into the same files.
add_custom_target(monilux_icons DEPENDS ${GENERATED_DIR}/tray-icons.rc)
configure_file(res/version.h.in ${GENERATED_DIR}/version.h @ONLY)
target_link_libraries(monilux_app PUBLIC monilux_core avrt bcrypt cfgmgr32 comctl32 comsuppw d2d1 dwmapi dwrite dxva2 hid ole32 oleaut32 powrprof shcore shell32 shlwapi uxtheme version uiautomationcore wbemuuid windowsapp winhttp winmm wtsapi32)
# The Store program does not contain the part that starts a setup program.
foreach(program Monilux MoniluxStore)
    add_executable(${program} WIN32
        src/platform/installer.cpp
        ${GENERATED_DIR}/tray-icons.rc
        ${GENERATED_DIR}/languages.rc
        res/monilux.rc
        res/monilux.manifest)
    add_dependencies(${program} monilux_icons)
    target_include_directories(${program} PRIVATE ${GENERATED_DIR})
    target_link_libraries(${program} PRIVATE monilux_app)
    target_link_options(${program} PRIVATE "$<$<CONFIG:Release>:/OPT:REF;/OPT:ICF>")
endforeach()
target_compile_definitions(MoniluxStore PRIVATE MONILUX_STORE)

enable_testing()
add_executable(monilux_tests
    tests/test_main.cpp
    tests/test_features.cpp
    tests/test_looks.cpp
    tests/test_scenes.cpp
    tests/test_percent.cpp
    tests/test_shade.cpp
    tests/test_ambient.cpp
    tests/test_awake.cpp
    tests/test_known_programs.cpp
    tests/test_command.cpp
    tests/test_reg_line.cpp
    tests/test_transfer.cpp
    tests/test_event_log.cpp
    tests/test_flyout_layout.cpp
    tests/test_games.cpp
    tests/test_i18n.cpp
    tests/test_text_edit.cpp
    tests/test_key_binding.cpp
    tests/test_schedule.cpp
    tests/test_schedule_list.cpp
    tests/test_scrollbar.cpp
    tests/test_motion.cpp
    tests/test_clock_schedule.cpp
    tests/test_night_light.cpp
    tests/test_profiles.cpp
    tests/test_sun.cpp
    tests/test_monitor_labels.cpp
    tests/test_monitor_prefs.cpp
    tests/test_refresh_gate.cpp
    tests/test_settings.cpp
    tests/test_shortcuts.cpp
    tests/test_tray_style.cpp
    tests/test_tween.cpp
    tests/test_vcp.cpp
    tests/test_version.cpp
    tests/test_wallpaper_state.cpp
    tests/test_warmth.cpp
    tests/test_welcome_scene.cpp
    tests/test_worker.cpp)
target_link_libraries(monilux_tests PRIVATE monilux_core)
target_compile_definitions(monilux_tests PRIVATE MONILUX_LANG_DIR="${CMAKE_CURRENT_SOURCE_DIR}/lang")
target_include_directories(monilux_tests SYSTEM PRIVATE third_party/doctest)
add_test(NAME unit COMMAND monilux_tests)
