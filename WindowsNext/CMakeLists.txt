cmake_minimum_required(VERSION 3.21)
project(MTBStudioXNext LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
# Required: fail the configure step rather than silently use an older standard.
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(WIN32)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS Source/AppShell/trace_kernel.inl)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/Source/AppShell/trace_kernel.inl" MTB_TRACE_KERNEL)
configure_file(Source/AppShell/trace_shader.hpp.in trace_shader.hpp @ONLY)
function(mtb_trace target)
  target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
  target_link_libraries(${target} PRIVATE d3d11 d3dcompiler shell32 uuid)
endfunction()
configure_file(Source/AppShell/alpine.rc.in alpine.rc @ONLY)
add_executable(mtbstudiox_pro WIN32 Source/AppShell/main.cpp Source/AppShell/preview_host.cpp "${CMAKE_CURRENT_BINARY_DIR}/alpine.rc")
mtb_trace(mtbstudiox_pro)
target_compile_definitions(mtbstudiox_pro PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(mtbstudiox_pro PRIVATE user32 gdi32 shell32 ole32 uuid dxgi d3d12 psapi windowscodecs comdlg32 d3dcompiler dbghelp winmm sapi)
target_sources(mtbstudiox_pro PRIVATE Source/Core/audio_optional_codec_decoder.cpp)
target_compile_definitions(mtbstudiox_pro PRIVATE MTB_GROUNDED_PREVIEW)
# Compile the generator with the application's own MSVC runtime selection.
target_sources(mtbstudiox_pro PRIVATE Source/Core/grounded_preview.cpp
  "${CMAKE_CURRENT_SOURCE_DIR}/../packages/character_generation/patch38/src/skeleton_pose.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/../packages/character_generation/patch38/src/two_bone_ik.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/../packages/procedural_generation/patch35/src/generation.cpp")
target_include_directories(mtbstudiox_pro PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/../packages/character_generation/patch38/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/../packages/procedural_generation/patch35/include")
if(MINGW)
  target_link_options(mtbstudiox_pro PRIVATE -municode)
  target_sources(mtbstudiox_pro PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../packages/mingw_windows_guids.cpp")
  target_link_libraries(mtbstudiox_pro PRIVATE msimg32 mfplat mfreadwrite mfuuid ksuser)
  set(MTB_RESIZE_CSO "" CACHE FILEPATH "Precompiled resize_rgba.cso for MinGW packaging")
  if(MTB_RESIZE_CSO)
    add_custom_target(mtb_copy_resize_shader
      COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:mtbstudiox_pro>"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${MTB_RESIZE_CSO}"
        "$<TARGET_FILE_DIR:mtbstudiox_pro>/resize_rgba.cso" VERBATIM)
    add_dependencies(mtbstudiox_pro mtb_copy_resize_shader)
  endif()
endif()
set_target_properties(mtbstudiox_pro PROPERTIES OUTPUT_NAME "MTBStudioX Pro")
# Build version stamped into the executable (Properties > Details). The
# full-regression workflow sets it; local builds stay 0.0.0.0.
set(MTB_BUILD_VERSION "0.0.0.0" CACHE STRING "Four-part build version, each part 0-65535")
set(MTB_BUILD_COMMIT "development" CACHE STRING "Commit the build came from")
if(NOT MTB_BUILD_VERSION MATCHES "^([0-9]+)\\.([0-9]+)\\.([0-9]+)\\.([0-9]+)$")
  message(FATAL_ERROR "MTB_BUILD_VERSION must be four numbers like 2026.12.14.97, not '${MTB_BUILD_VERSION}'")
endif()
foreach(part 1 2 3 4)
  set(MTB_VERSION_${part} "${CMAKE_MATCH_${part}}")
  if(MTB_VERSION_${part} GREATER 65535)
    message(FATAL_ERROR "MTB_BUILD_VERSION part ${part} is over 65535")
  endif()
endforeach()
if(NOT MTB_BUILD_COMMIT MATCHES "^[0-9A-Za-z._-]+$")
  message(FATAL_ERROR "MTB_BUILD_COMMIT may only hold letters, digits, dots, dashes and underscores")
endif()
configure_file(Source/AppShell/version.rc.in "${CMAKE_CURRENT_BINARY_DIR}/version.rc" @ONLY)
target_compile_definitions(mtbstudiox_pro PRIVATE "MTB_BUILD_VERSION_TEXT=\"${MTB_BUILD_VERSION}\"" "MTB_BUILD_COMMIT_TEXT=\"${MTB_BUILD_COMMIT}\"")
target_sources(mtbstudiox_pro PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/version.rc")
# Application manifest (long-path support), merged by the MSVC linker.
if(MSVC)
  target_sources(mtbstudiox_pro PRIVATE Source/AppShell/app.manifest)
endif()
if(MSVC)
  target_link_options(mtbstudiox_pro PRIVATE /DEBUG /MAP /STACK:8388608)
endif()
# Link the C++ runtime into the application, so the download runs on a PC
# without the Visual C++ Redistributable (no "MSVCP140.dll is missing").
# Only the application: tests keep the default DLL runtime.
option(MTB_STATIC_RUNTIME "Link the MSVC runtime statically into MTBStudioX Pro.exe" ON)
# Delay-load Media Foundation, so the application starts on Windows N
# editions without the Media Feature Pack; media_foundation_available()
# guards every call into it.
if(MSVC)
  target_link_options(mtbstudiox_pro PRIVATE /DELAYLOAD:mfplat.dll /DELAYLOAD:mfreadwrite.dll)
  target_link_libraries(mtbstudiox_pro PRIVATE delayimp)
endif()
if(MSVC AND MTB_STATIC_RUNTIME)
  set_property(TARGET mtbstudiox_pro PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
endif()

option(MTB_ENABLE_LIBVLC "Enable optional libVLC general-media playback provider" OFF)
if(MTB_ENABLE_LIBVLC)
 find_path(MTB_LIBVLC_INCLUDE_DIR vlc/vlc.h REQUIRED)
 find_library(MTB_LIBVLC_LIBRARY NAMES libvlc vlc REQUIRED)
 if(WIN32)
  target_compile_definitions(mtbstudiox_pro PRIVATE MTB_ENABLE_LIBVLC)
  target_include_directories(mtbstudiox_pro PRIVATE "${MTB_LIBVLC_INCLUDE_DIR}")
  target_link_libraries(mtbstudiox_pro PRIVATE "${MTB_LIBVLC_LIBRARY}")
 endif()
endif()

option(MTB_ENABLE_SDL3 "Enable optional SDL3 controller provider" OFF)
if(WIN32 AND MTB_ENABLE_SDL3)
 find_package(SDL3 CONFIG REQUIRED)
 target_compile_definitions(mtbstudiox_pro PRIVATE MTB_ENABLE_SDL3)
 target_link_libraries(mtbstudiox_pro PRIVATE SDL3::SDL3)
endif()

include(CTest)
include("${CMAKE_CURRENT_SOURCE_DIR}/../integrations/math/MC1000/compute.cmake")
if(WIN32)
  mtb_add_compute(mtbstudiox_pro)
endif()

# Regression tests use assert() and must keep it in Release. MSVC prints
# warning D9025 once per test when /UNDEBUG overrides CMake's /DNDEBUG, so on
# MSVC force-include Tests/keep_asserts.hpp, which undefines NDEBUG first.
# assert_enabled_test fails if this stops working.
set(MTB_KEEP_ASSERTS_HEADER "${CMAKE_CURRENT_SOURCE_DIR}/Tests/keep_asserts.hpp")
function(mtb_keep_asserts target)
 if(MSVC)
  target_compile_options(${target} PRIVATE "/FI${MTB_KEEP_ASSERTS_HEADER}")
 else()
  target_compile_options(${target} PRIVATE -UNDEBUG)
 endif()
endfunction()

# Full regression is opt-in; routine development uses a focused smoke suite.
option(MTB_FULL_TEST_SUITE "Build every MTBStudioX regression test" OFF)
# The packages entry point already adds these targets before WindowsNext.
if(WIN32 AND BUILD_TESTING AND MTB_FULL_TEST_SUITE AND NOT TARGET mtb_grounded_character)
 add_subdirectory(../packages pro_modules)
endif()
if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(settings_test Tests/settings_test.cpp)
 add_test(NAME settings_test COMMAND settings_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(capabilities_test Tests/capabilities_test.cpp)
 add_test(NAME capabilities_test COMMAND capabilities_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(backend_registry_test Tests/backend_registry_test.cpp)
 add_test(NAME backend_registry_test COMMAND backend_registry_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(engine_services_test Tests/engine_services_test.cpp)
 add_test(NAME engine_services_test COMMAND engine_services_test)
endif()

# NPU detection loads dxcore.dll at run time (Core/system_info.hpp); no option or import library needed.

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(upscale_selection_test Tests/upscale_selection_test.cpp)
 add_test(NAME upscale_selection_test COMMAND upscale_selection_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(cpu_upscale_test Tests/cpu_upscale_test.cpp)
 add_test(NAME cpu_upscale_test COMMAND cpu_upscale_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(upscale_runtime_test Tests/upscale_runtime_test.cpp)
 add_test(NAME upscale_runtime_test COMMAND upscale_runtime_test)
endif()


if(WIN32 AND MSVC)
 get_filename_component(MTB_SDK_ROOT "$ENV{WindowsSdkDir}" ABSOLUTE)
 find_program(MTB_FXC NAMES fxc.exe HINTS "${MTB_SDK_ROOT}/bin/$ENV{WindowsSDKVersion}/x64")
 if(NOT MTB_FXC)
  file(GLOB MTB_FXC_CANDIDATES "C:/Program Files (x86)/Windows Kits/10/bin/*/x64/fxc.exe")
  list(SORT MTB_FXC_CANDIDATES COMPARE NATURAL ORDER DESCENDING)
  if(MTB_FXC_CANDIDATES)
   list(GET MTB_FXC_CANDIDATES 0 MTB_FXC)
  endif()
 endif()
 if(NOT MTB_FXC)
  message(FATAL_ERROR "Windows SDK fxc.exe required for resize shader compilation")
 endif()
 set(MTB_RESIZE_SHADER "${CMAKE_CURRENT_BINARY_DIR}/resize_rgba.cso")
 add_custom_command(OUTPUT "${MTB_RESIZE_SHADER}"
  COMMAND "${MTB_FXC}" /nologo /T cs_5_1 /E main /Fo "${MTB_RESIZE_SHADER}" "${CMAKE_CURRENT_SOURCE_DIR}/Source/Shaders/resize_rgba.hlsl"
  DEPENDS Source/Shaders/resize_rgba.hlsl VERBATIM)
 add_custom_target(mtb_resize_shader DEPENDS "${MTB_RESIZE_SHADER}")
 add_dependencies(mtbstudiox_pro mtb_resize_shader)
 add_custom_command(TARGET mtbstudiox_pro POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different "${MTB_RESIZE_SHADER}" "$<TARGET_FILE_DIR:mtbstudiox_pro>/resize_rgba.cso" VERBATIM)
endif()

if(WIN32 AND MSVC AND BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(dx12_resize_test Tests/dx12_resize_test.cpp)
 target_compile_definitions(dx12_resize_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
 target_link_libraries(dx12_resize_test PRIVATE d3d12 dxgi)
 add_dependencies(dx12_resize_test mtb_resize_shader)
 add_test(NAME dx12_resize_test COMMAND dx12_resize_test "${MTB_RESIZE_SHADER}")
 set_tests_properties(dx12_resize_test PROPERTIES TIMEOUT 120)
endif()

if(WIN32 AND BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(image_wic_test Tests/image_wic_test.cpp)
 target_compile_definitions(image_wic_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
 target_link_libraries(image_wic_test PRIVATE windowscodecs ole32 uuid)
 add_test(NAME image_wic_test COMMAND image_wic_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 find_package(Threads REQUIRED)
 add_executable(background_job_test Tests/background_job_test.cpp)
 target_link_libraries(background_job_test PRIVATE Threads::Threads)
 add_test(NAME background_job_test COMMAND background_job_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(image_budget_test Tests/image_budget_test.cpp)
 add_test(NAME image_budget_test COMMAND image_budget_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(processing_stats_test Tests/processing_stats_test.cpp)
 add_test(NAME processing_stats_test COMMAND processing_stats_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 mtb_add_compute_test()
 add_executable(mtb_mc1000_core_check ../integrations/math/MC1000/mc1000_core_test.cpp)
 mtb_keep_asserts(mtb_mc1000_core_check)
 add_test(NAME mc1000_core_test COMMAND mtb_mc1000_core_check)
 # Test the shared header at its minimum supported standard as well as the engine's C++20.
 add_executable(mtb_mc1000_core_cpp17 ../integrations/math/MC1000/mc1000_core_test.cpp)
 set_property(TARGET mtb_mc1000_core_cpp17 PROPERTY CXX_STANDARD 17)
 mtb_keep_asserts(mtb_mc1000_core_cpp17)
 add_test(NAME mc1000_core_cpp17_test COMMAND mtb_mc1000_core_cpp17)
 add_executable(lsr_path_reference_test Tests/lsr_path_reference_test.cpp)
 add_test(NAME lsr_path_reference_test COMMAND lsr_path_reference_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(lsr_render_features_test Tests/lsr_render_features_test.cpp)
 add_test(NAME lsr_render_features_test COMMAND lsr_render_features_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(lsr_graphics_diagnostics_test Tests/lsr_graphics_diagnostics_test.cpp)
 add_test(NAME lsr_graphics_diagnostics_test COMMAND lsr_graphics_diagnostics_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(frame_history_test Tests/frame_history_test.cpp)
 add_test(NAME frame_history_test COMMAND frame_history_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(platformer_motion_test Tests/platformer_motion_test.cpp)
 add_test(NAME platformer_motion_test COMMAND platformer_motion_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(survival_camera_test Tests/survival_camera_test.cpp)
 add_test(NAME survival_camera_test COMMAND survival_camera_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(survival_camera_transition_test Tests/survival_camera_transition_test.cpp)
 add_test(NAME survival_camera_transition_test COMMAND survival_camera_transition_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(fighting_team_elimination_test Tests/fighting_team_elimination_test.cpp)
 add_test(NAME fighting_team_elimination_test COMMAND fighting_team_elimination_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(scene2d_test Tests/scene2d_test.cpp)
 add_test(NAME scene2d_test COMMAND scene2d_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(fighting_hitboxes_test Tests/fighting_hitboxes_test.cpp)
 add_test(NAME fighting_hitboxes_test COMMAND fighting_hitboxes_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(parallax_rig_test Tests/parallax_rig_test.cpp)
 add_test(NAME parallax_rig_test COMMAND parallax_rig_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(sprite_atlas_test Tests/sprite_atlas_test.cpp)
 add_test(NAME sprite_atlas_test COMMAND sprite_atlas_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(sprite_scene_test Tests/sprite_scene_test.cpp)
 add_test(NAME sprite_scene_test COMMAND sprite_scene_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(sprite_playback_test Tests/sprite_playback_test.cpp)
 add_test(NAME sprite_playback_test COMMAND sprite_playback_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(sprite_render_commands_test Tests/sprite_render_commands_test.cpp)
 add_test(NAME sprite_render_commands_test COMMAND sprite_render_commands_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(sprite_quad_test Tests/sprite_quad_test.cpp)
 add_test(NAME sprite_quad_test COMMAND sprite_quad_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(sprite_vertex_batch_test Tests/sprite_vertex_batch_test.cpp)
 add_test(NAME sprite_vertex_batch_test COMMAND sprite_vertex_batch_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE AND WIN32)
 add_executable(dx12_sprite_buffer_test Tests/dx12_sprite_buffer_test.cpp)
 target_compile_definitions(dx12_sprite_buffer_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
 target_link_libraries(dx12_sprite_buffer_test PRIVATE d3d12 dxgi)
 add_test(NAME dx12_sprite_buffer_test COMMAND dx12_sprite_buffer_test)
 set_tests_properties(dx12_sprite_buffer_test PROPERTIES SKIP_RETURN_CODE 77)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE AND WIN32)
 add_executable(dx12_sprite_textures_test Tests/dx12_sprite_textures_test.cpp)
 target_compile_definitions(dx12_sprite_textures_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
 target_link_libraries(dx12_sprite_textures_test PRIVATE d3d12 dxgi)
 add_test(NAME dx12_sprite_textures_test COMMAND dx12_sprite_textures_test)
 set_tests_properties(dx12_sprite_textures_test PROPERTIES SKIP_RETURN_CODE 77)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE AND WIN32)
 add_executable(dx12_sprite_pipeline_test Tests/dx12_sprite_pipeline_test.cpp)
 target_compile_definitions(dx12_sprite_pipeline_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
 target_link_libraries(dx12_sprite_pipeline_test PRIVATE d3d12 dxgi d3dcompiler)
 add_test(NAME dx12_sprite_pipeline_test COMMAND dx12_sprite_pipeline_test)
 set_tests_properties(dx12_sprite_pipeline_test PROPERTIES SKIP_RETURN_CODE 77)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE AND WIN32)
 add_executable(dx12_sprite_draw_test Tests/dx12_sprite_draw_test.cpp)
 target_compile_definitions(dx12_sprite_draw_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
 target_link_libraries(dx12_sprite_draw_test PRIVATE d3d12 dxgi d3dcompiler)
 add_test(NAME dx12_sprite_draw_test COMMAND dx12_sprite_draw_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE AND WIN32)
 add_executable(dx12_sprite_frame_test Tests/dx12_sprite_frame_test.cpp)
 target_compile_definitions(dx12_sprite_frame_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
 target_link_libraries(dx12_sprite_frame_test PRIVATE d3d12 dxgi d3dcompiler)
 add_test(NAME dx12_sprite_frame_test COMMAND dx12_sprite_frame_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE AND WIN32)
 add_executable(dx12_sprite_upload_test Tests/dx12_sprite_upload_test.cpp)
 target_compile_definitions(dx12_sprite_upload_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
 target_link_libraries(dx12_sprite_upload_test PRIVATE d3d12 dxgi)
 add_test(NAME dx12_sprite_upload_test COMMAND dx12_sprite_upload_test)
 set_tests_properties(dx12_sprite_upload_test PROPERTIES SKIP_RETURN_CODE 77)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE AND WIN32)
 add_executable(dx12_sprite_image_test Tests/dx12_sprite_image_test.cpp)
 target_compile_definitions(dx12_sprite_image_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
 target_link_libraries(dx12_sprite_image_test PRIVATE d3d12 dxgi windowscodecs ole32)
 add_test(NAME dx12_sprite_image_test COMMAND dx12_sprite_image_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE AND WIN32)
 add_executable(dx12_sprite_cache_test Tests/dx12_sprite_cache_test.cpp)
 target_compile_definitions(dx12_sprite_cache_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
 target_link_libraries(dx12_sprite_cache_test PRIVATE d3d12 dxgi d3dcompiler windowscodecs ole32)
 add_test(NAME dx12_sprite_cache_test COMMAND dx12_sprite_cache_test)
 set_tests_properties(dx12_sprite_cache_test PROPERTIES SKIP_RETURN_CODE 77)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE AND WIN32)
 add_executable(dx12_image_preview_test Tests/dx12_image_preview_test.cpp)
 target_compile_definitions(dx12_image_preview_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
 target_link_libraries(dx12_image_preview_test PRIVATE d3d12 dxgi d3dcompiler windowscodecs ole32)
 add_test(NAME dx12_image_preview_test COMMAND dx12_image_preview_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(parallax_camera_test Tests/parallax_camera_test.cpp)
 add_test(NAME parallax_camera_test COMMAND parallax_camera_test)
 add_executable(image_fit_test Tests/image_fit_test.cpp)
 add_test(NAME image_fit_test COMMAND image_fit_test)
endif()


if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(sprite_facing_test Tests/sprite_facing_test.cpp)
 add_test(NAME sprite_facing_test COMMAND sprite_facing_test)
endif()
if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(sprite_animation_controller_test Tests/sprite_animation_controller_test.cpp)
 add_test(NAME sprite_animation_controller_test COMMAND sprite_animation_controller_test)
endif()
if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(sprite_animation_binding_test Tests/sprite_animation_binding_test.cpp)
 add_test(NAME sprite_animation_binding_test COMMAND sprite_animation_binding_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(sprite_character_set_test Tests/sprite_character_set_test.cpp)
 add_test(NAME sprite_character_set_test COMMAND sprite_character_set_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(fighting_input_buffer_test Tests/fighting_input_buffer_test.cpp)
 add_test(NAME fighting_input_buffer_test COMMAND fighting_input_buffer_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(fighting_input_router_test Tests/fighting_input_router_test.cpp)
 add_test(NAME fighting_input_router_test COMMAND fighting_input_router_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(fighting_command_dispatch_test Tests/fighting_command_dispatch_test.cpp)
 add_test(NAME fighting_command_dispatch_test COMMAND fighting_command_dispatch_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(survival_controls_test Tests/survival_controls_test.cpp)
 add_test(NAME survival_controls_test COMMAND survival_controls_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(survival_character_motion_test Tests/survival_character_motion_test.cpp)
 add_test(NAME survival_character_motion_test COMMAND survival_character_motion_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(survival_collision_test Tests/survival_collision_test.cpp)
 add_test(NAME survival_collision_test COMMAND survival_collision_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(survival_motion_providers_test Tests/survival_motion_providers_test.cpp)
 add_test(NAME survival_motion_providers_test COMMAND survival_motion_providers_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(input_mapping_test Tests/input_mapping_test.cpp)
 add_test(NAME input_mapping_test COMMAND input_mapping_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(gamepad_mapping_test Tests/gamepad_mapping_test.cpp)
 add_test(NAME gamepad_mapping_test COMMAND gamepad_mapping_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE AND WIN32)
 add_executable(windows_gamepad_test Tests/windows_gamepad_test.cpp)
 target_compile_definitions(windows_gamepad_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
 add_test(NAME windows_gamepad_test COMMAND windows_gamepad_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(sdl_mapping_loader_test Tests/sdl_mapping_loader_test.cpp)
 add_test(NAME sdl_mapping_loader_test COMMAND sdl_mapping_loader_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(button_gestures_test Tests/button_gestures_test.cpp)
 add_test(NAME button_gestures_test COMMAND button_gestures_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(hardware_bridge_test Tests/hardware_bridge_test.cpp)
 add_test(NAME hardware_bridge_test COMMAND hardware_bridge_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(hardware_calibration_test Tests/hardware_calibration_test.cpp)
 add_test(NAME hardware_calibration_test COMMAND hardware_calibration_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE AND WIN32)
 add_executable(windows_hid_discovery_test Tests/windows_hid_discovery_test.cpp)
 target_link_libraries(windows_hid_discovery_test PRIVATE user32)
 add_test(NAME windows_hid_discovery_test COMMAND windows_hid_discovery_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(hardware_report_test Tests/hardware_report_test.cpp)
 add_test(NAME hardware_report_test COMMAND hardware_report_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(hardware_session_test Tests/hardware_session_test.cpp)
 add_test(NAME hardware_session_test COMMAND hardware_session_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE AND WIN32)
 add_executable(windows_hid_input_test Tests/windows_hid_input_test.cpp)
 target_compile_definitions(windows_hid_input_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
 target_link_libraries(windows_hid_input_test PRIVATE user32)
 add_test(NAME windows_hid_input_test COMMAND windows_hid_input_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(input_providers_test Tests/input_providers_test.cpp)
 add_test(NAME input_providers_test COMMAND input_providers_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(controller_profiles_test Tests/controller_profiles_test.cpp)
 add_test(NAME controller_profiles_test COMMAND controller_profiles_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(fighting_gamepad_test Tests/fighting_gamepad_test.cpp)
 add_test(NAME fighting_gamepad_test COMMAND fighting_gamepad_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(fighting_gamepad_dispatch_test Tests/fighting_gamepad_dispatch_test.cpp)
 add_test(NAME fighting_gamepad_dispatch_test COMMAND fighting_gamepad_dispatch_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(fighting_move_execution_test Tests/fighting_move_execution_test.cpp)
 add_test(NAME fighting_move_execution_test COMMAND fighting_move_execution_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(fighting_damage_test Tests/fighting_damage_test.cpp)
 add_test(NAME fighting_damage_test COMMAND fighting_damage_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(fighting_roster_health_test Tests/fighting_roster_health_test.cpp)
 add_test(NAME fighting_roster_health_test COMMAND fighting_roster_health_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(fighting_match_runtime_test Tests/fighting_match_runtime_test.cpp)
 add_test(NAME fighting_match_runtime_test COMMAND fighting_match_runtime_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(fighting_roster_assets_test Tests/fighting_roster_assets_test.cpp)
 add_test(NAME fighting_roster_assets_test COMMAND fighting_roster_assets_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(fighting_scene_test Tests/fighting_scene_test.cpp)
 add_test(NAME fighting_scene_test COMMAND fighting_scene_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(fighting_movement_test Tests/fighting_movement_test.cpp)
 add_test(NAME fighting_movement_test COMMAND fighting_movement_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(fighting_dynamic_hitboxes_test Tests/fighting_dynamic_hitboxes_test.cpp)
 add_test(NAME fighting_dynamic_hitboxes_test COMMAND fighting_dynamic_hitboxes_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(fighting_sprite_assets_test Tests/fighting_sprite_assets_test.cpp)
 add_test(NAME fighting_sprite_assets_test COMMAND fighting_sprite_assets_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(fighting_animation_config_test Tests/fighting_animation_config_test.cpp)
 add_test(NAME fighting_animation_config_test COMMAND fighting_animation_config_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(fighting_roster_config_test Tests/fighting_roster_config_test.cpp)
 add_test(NAME fighting_roster_config_test COMMAND fighting_roster_config_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 find_package(Threads REQUIRED)
 add_executable(asset_decode_queue_test Tests/asset_decode_queue_test.cpp)
 target_compile_features(asset_decode_queue_test PRIVATE cxx_std_20)
 target_link_libraries(asset_decode_queue_test PRIVATE Threads::Threads)
 add_test(NAME asset_decode_queue_test COMMAND asset_decode_queue_test)
 set_tests_properties(asset_decode_queue_test PROPERTIES TIMEOUT 15)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(stage_background_test Tests/stage_background_test.cpp)
 target_compile_features(stage_background_test PRIVATE cxx_std_20)
 add_test(NAME stage_background_test COMMAND stage_background_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(stage_objects_test Tests/stage_objects_test.cpp)
 target_compile_features(stage_objects_test PRIVATE cxx_std_20)
 add_test(NAME stage_objects_test COMMAND stage_objects_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(stage_config_test Tests/stage_config_test.cpp)
 target_compile_features(stage_config_test PRIVATE cxx_std_20)
 add_test(NAME stage_config_test COMMAND stage_config_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(stage_package_test Tests/stage_package_test.cpp)
 target_compile_features(stage_package_test PRIVATE cxx_std_20)
 add_test(NAME stage_package_test COMMAND stage_package_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(stage_zip_test Tests/stage_zip_test.cpp)
 target_compile_features(stage_zip_test PRIVATE cxx_std_20)
 add_test(NAME stage_zip_test COMMAND stage_zip_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(stage_physics_bridge_test Tests/stage_physics_bridge_test.cpp)
 target_compile_features(stage_physics_bridge_test PRIVATE cxx_std_20)
 add_test(NAME stage_physics_bridge_test COMMAND stage_physics_bridge_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(stage_character_health_test Tests/stage_character_health_test.cpp)
 target_compile_features(stage_character_health_test PRIVATE cxx_std_20)
 add_test(NAME stage_character_health_test COMMAND stage_character_health_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(stage_checkpoint_test Tests/stage_checkpoint_test.cpp)
 target_compile_features(stage_checkpoint_test PRIVATE cxx_std_20)
 add_test(NAME stage_checkpoint_test COMMAND stage_checkpoint_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(stage_effects_test Tests/stage_effects_test.cpp)
 target_compile_features(stage_effects_test PRIVATE cxx_std_20)
 add_test(NAME stage_effects_test COMMAND stage_effects_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(stage_finishers_test Tests/stage_finishers_test.cpp)
 target_compile_features(stage_finishers_test PRIVATE cxx_std_20)
 add_test(NAME stage_finishers_test COMMAND stage_finishers_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(stage_transition_test Tests/stage_transition_test.cpp)
 target_compile_features(stage_transition_test PRIVATE cxx_std_20)
 add_test(NAME stage_transition_test COMMAND stage_transition_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(stage_state_test Tests/stage_state_test.cpp)
 target_compile_features(stage_state_test PRIVATE cxx_std_20)
 add_test(NAME stage_state_test COMMAND stage_state_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(stage_camera_transition_test Tests/stage_camera_transition_test.cpp)
 target_compile_features(stage_camera_transition_test PRIVATE cxx_std_20)
 add_test(NAME stage_camera_transition_test COMMAND stage_camera_transition_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(stage_finisher_collision_test Tests/stage_finisher_collision_test.cpp)
 target_compile_features(stage_finisher_collision_test PRIVATE cxx_std_20)
 add_test(NAME stage_finisher_collision_test COMMAND stage_finisher_collision_test)
endif()


# Keep assertion-based regression checks enabled in Release builds.
if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 foreach(t settings_test backend_registry_test engine_services_test upscale_selection_test cpu_upscale_test upscale_runtime_test parallax_camera_test parallax_rig_test image_fit_test sprite_animation_controller_test sprite_animation_binding_test sprite_character_set_test)
  mtb_keep_asserts(${t})
 endforeach()
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(platformer_controller_test Tests/platformer_controller_test.cpp)
 target_compile_features(platformer_controller_test PRIVATE cxx_std_20)
 add_test(NAME platformer_controller_test COMMAND platformer_controller_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(survival_runtime_test Tests/survival_runtime_test.cpp)
 target_compile_features(survival_runtime_test PRIVATE cxx_std_20)
 add_test(NAME survival_runtime_test COMMAND survival_runtime_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(fighting_stage_runtime_test Tests/fighting_stage_runtime_test.cpp)
 target_compile_features(fighting_stage_runtime_test PRIVATE cxx_std_20)
 add_test(NAME fighting_stage_runtime_test COMMAND fighting_stage_runtime_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(platformer_physics_character_test Tests/platformer_physics_character_test.cpp)
 target_compile_features(platformer_physics_character_test PRIVATE cxx_std_20)
 add_test(NAME platformer_physics_character_test COMMAND platformer_physics_character_test)
 add_executable(survival_physics_character_test Tests/survival_physics_character_test.cpp)
 target_compile_features(survival_physics_character_test PRIVATE cxx_std_20)
 add_test(NAME survival_physics_character_test COMMAND survival_physics_character_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(fighting_physics_runtime_test Tests/fighting_physics_runtime_test.cpp)
 target_compile_features(fighting_physics_runtime_test PRIVATE cxx_std_20)
 add_test(NAME fighting_physics_runtime_test COMMAND fighting_physics_runtime_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(platformer_abilities_test Tests/platformer_abilities_test.cpp)
 target_compile_features(platformer_abilities_test PRIVATE cxx_std_20)
 add_test(NAME platformer_abilities_test COMMAND platformer_abilities_test)
 add_executable(survival_inventory_test Tests/survival_inventory_test.cpp)
 target_compile_features(survival_inventory_test PRIVATE cxx_std_20)
 add_test(NAME survival_inventory_test COMMAND survival_inventory_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(transport_economy_test Tests/transport_economy_test.cpp)
 target_compile_features(transport_economy_test PRIVATE cxx_std_20)
 add_test(NAME transport_economy_test COMMAND transport_economy_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(sim_make_engine_registry_test Tests/sim_make_engine_registry_test.cpp)
 target_compile_features(sim_make_engine_registry_test PRIVATE cxx_std_20)
 add_test(NAME sim_make_engine_registry_test COMMAND sim_make_engine_registry_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(sim_make_ai_policy_test Tests/sim_make_ai_policy_test.cpp)
 target_compile_features(sim_make_ai_policy_test PRIVATE cxx_std_20)
 add_test(NAME sim_make_ai_policy_test COMMAND sim_make_ai_policy_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(hybrid_project_session_test Tests/hybrid_project_session_test.cpp)
 target_compile_features(hybrid_project_session_test PRIVATE cxx_std_20)
 add_test(NAME hybrid_project_session_test COMMAND hybrid_project_session_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(hybrid_engine_test Tests/hybrid_engine_test.cpp)
 target_compile_features(hybrid_engine_test PRIVATE cxx_std_20)
 add_test(NAME hybrid_engine_test COMMAND hybrid_engine_test)
endif()

if(WIN32 AND BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(hybrid_asset_pipeline_test Tests/hybrid_asset_pipeline_test.cpp Source/Core/audio_optional_codec_decoder.cpp)
 target_compile_features(hybrid_asset_pipeline_test PRIVATE cxx_std_20)
 add_test(NAME hybrid_asset_pipeline_test COMMAND hybrid_asset_pipeline_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(hybrid_project_persistence_test Tests/hybrid_project_persistence_test.cpp)
 target_compile_features(hybrid_project_persistence_test PRIVATE cxx_std_20)
 add_test(NAME hybrid_project_persistence_test COMMAND hybrid_project_persistence_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(hybrid_project_files_test Tests/hybrid_project_files_test.cpp)
 target_compile_features(hybrid_project_files_test PRIVATE cxx_std_20)
 add_test(NAME hybrid_project_files_test COMMAND hybrid_project_files_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(hybrid_input_router_test Tests/hybrid_input_router_test.cpp)
 target_compile_features(hybrid_input_router_test PRIVATE cxx_std_20)
 add_test(NAME hybrid_input_router_test COMMAND hybrid_input_router_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(wav_stream_decoder_test Tests/wav_stream_decoder_test.cpp)
 target_compile_features(wav_stream_decoder_test PRIVATE cxx_std_20)
 target_link_libraries(wav_stream_decoder_test PRIVATE Threads::Threads)
 add_test(NAME wav_stream_decoder_test COMMAND wav_stream_decoder_test)
 add_executable(audio_codec_registry_test Tests/audio_codec_registry_test.cpp)
 target_compile_features(audio_codec_registry_test PRIVATE cxx_std_20)
 add_test(NAME audio_codec_registry_test COMMAND audio_codec_registry_test)
 add_executable(audio_asset_importer_test Tests/audio_asset_importer_test.cpp Source/Core/audio_optional_codec_decoder.cpp)
 target_compile_features(audio_asset_importer_test PRIVATE cxx_std_20)
 add_test(NAME audio_asset_importer_test COMMAND audio_asset_importer_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(audio_stream_buffer_test Tests/audio_stream_buffer_test.cpp)
 target_compile_features(audio_stream_buffer_test PRIVATE cxx_std_20)
 add_test(NAME audio_stream_buffer_test COMMAND audio_stream_buffer_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(audio_service_test Tests/audio_service_test.cpp)
 target_compile_features(audio_service_test PRIVATE cxx_std_20)
 add_test(NAME audio_service_test COMMAND audio_service_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(wav_decoder_test Tests/wav_decoder_test.cpp)
 target_compile_features(wav_decoder_test PRIVATE cxx_std_20)
 add_test(NAME wav_decoder_test COMMAND wav_decoder_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(audio_mixer_test Tests/audio_mixer_test.cpp)
 target_compile_features(audio_mixer_test PRIVATE cxx_std_20)
 add_test(NAME audio_mixer_test COMMAND audio_mixer_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(audio_event_router_test Tests/audio_event_router_test.cpp)
 target_compile_features(audio_event_router_test PRIVATE cxx_std_20)
 add_test(NAME audio_event_router_test COMMAND audio_event_router_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(hybrid_audio_integration_test Tests/hybrid_audio_integration_test.cpp Source/Core/audio_optional_codec_decoder.cpp)
 target_compile_features(hybrid_audio_integration_test PRIVATE cxx_std_20)
 add_test(NAME hybrid_audio_integration_test COMMAND hybrid_audio_integration_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(audio_gameplay_events_test Tests/audio_gameplay_events_test.cpp)
 target_compile_features(audio_gameplay_events_test PRIVATE cxx_std_20)
 add_test(NAME audio_gameplay_events_test COMMAND audio_gameplay_events_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(gameplay_runtime_audio_test Tests/gameplay_runtime_audio_test.cpp)
 target_compile_features(gameplay_runtime_audio_test PRIVATE cxx_std_20)
 add_test(NAME gameplay_runtime_audio_test COMMAND gameplay_runtime_audio_test)
endif()

if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(media_playback_router_test Tests/media_playback_router_test.cpp)
 target_compile_features(media_playback_router_test PRIVATE cxx_std_20)
 add_test(NAME media_playback_router_test COMMAND media_playback_router_test)
endif()


# Windows-only process CPU sampling verification.
if(WIN32 AND BUILD_TESTING)
 add_executable(cpu_monitor_test Tests/cpu_monitor_test.cpp)
 target_compile_features(cpu_monitor_test PRIVATE cxx_std_20)
 add_test(NAME cpu_monitor_test COMMAND cpu_monitor_test)
 add_executable(npu_detection_test Tests/npu_detection_test.cpp)
 target_compile_features(npu_detection_test PRIVATE cxx_std_20)
 target_compile_definitions(npu_detection_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
 target_link_libraries(npu_detection_test PRIVATE dxgi d3d12)
 mtb_keep_asserts(npu_detection_test)
 add_test(NAME npu_detection_test COMMAND npu_detection_test)
 # Capability-based hardware detection (CPU, RAM, adapters, VRAM, NPU via DXCore at run time).
 add_executable(system_info_test Tests/system_info_test.cpp)
 target_compile_features(system_info_test PRIVATE cxx_std_20)
 target_compile_definitions(system_info_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
 target_link_libraries(system_info_test PRIVATE dxgi d3d12)
 mtb_keep_asserts(system_info_test)
 add_test(NAME system_info_test COMMAND system_info_test)
endif()

# Register the focused checks in both configurations. Full builds already
# define some targets above with their own sources and link dependencies.
if(BUILD_TESTING)
 # One name per line, in alphabetical order, so branches that add tests merge.
 foreach(test_name
   assert_enabled
   atomic_file
   audio_asset_importer
   audio_mixer
   audio_waveform
   av_drift_monitor
   backend_registry
   build_info
   capabilities
   character_animation_persistence
   character_generation
   character_model
   character_model_load_edge
   character_skeleton
   character_skeleton_persistence
   character_voice_assignment
   clone_mode_workspace
   clone_scene_panel
   clone_scene_preview
   clone_scene_find_job
   clone_scene_model
   crash_prune
   crash_report
   crash_self_test_flag
   dialogue_edit
   dialogue_persistence
   dialogue_playhead_extent
   dialogue_track
   dialogue_voice
   dialogue_voice_binding
   dialogue_voice_generation_workflow
   engine_services
   fighting_command_repress
   fighting_hit_report
   fighting_input_buffer_fuzz
   fighting_knockback
   fighting_knockback_fuzz
   fighting_movement
   fighting_movement_contact
   fighting_physics_rollback
   fighting_preview_moves
   fighting_preview_soak
   fighting_roster_assets
   fighting_stage_runtime
   fixed_step_frame_pacing
   gameplay_frame_timer
   hybrid_asset_pipeline
   hybrid_audio_integration
   hybrid_engine
   hybrid_project_files
   hybrid_project_persistence
   hybrid_project_session
   image_budget
   import_outcome
   main_control_ids
   media_foundation_runtime
   media_import_job
   media_playback_router
   media_timeline_audio_sync
   media_timeline_editing
   media_timeline_image_sync
   media_timeline_mixer_sink
   media_timeline_playback
   media_timeline_subtitle_sync
   media_timeline_video_sync
   mp4_audio_timing
   panel_layout
   panel_sections
   parallax_rig
   path_within
   physics_character_cancel
   physics_provider_exception
   platformer_ability_timing
   play_camera
   play_camera_bounds
   play_camera_fuzz
   play_exit_gesture
   play_input_map
   processing_stats
   project_asset_removal
   project_video_asset_resolver
   project_wav_dialogue_audio_source
   settings
   sim_make_ai_policy
   sim_make_asset_browser
   sim_make_asset_catalog
   sim_make_character_model_import
   sim_make_runtime
   speech_generation_service
   sprite_atlas
   sprite_character_set
   sprite_face_toward
   sprite_playback
   stage_background
   stage_camera_transition_cancel
   stage_ceiling_landing
   stage_collision_resolve_fuzz
   stage_config
   stage_edit_history_edge
   stage_editor_document
   stage_editor_runtime_bridge
   stage_generation
   stage_lift_key_drag
   stage_object_checked_edit
   stage_object_editor
   stage_object_place
   stage_objects
   stage_one_way_platform_fuzz
   stage_lift_ride_fuzz
   stage_lift_obstacle_fuzz
   stage_editor_edit_fuzz
   stage_package
   stage_physics_basic
   stage_play
   stage_play_editor_soak
   stage_play_hazard
   stage_play_heal
   stage_play_lift
   stage_play_pickup
   stage_play_recovery
   stage_play_respawn
   stage_play_start
   stage_projectile_order
   stage_start_point_blocked
   stage_start_point_place
   stage_state_fuzz
   stage_transition_timing
   stage_view_drag
   stage_zip
   stage_zip_reference
   stage_zoom_anchor
   studio_layout
   subtitle_overlay
   survival_bridge_motion
   survival_inventory_fuzz
   survival_play
   survival_play_edge
   survival_play_soak
   survival_stalker_give_up
   survival_stalker_sight
   survival_wall_contact
   survival_won_input
   theme
   timeline_audio
   timeline_edit
   timeline_viewport
   timeline_viewport_shared_decoder
   timeline_viewport_windows_video
   transport_transit
   transport_world
   transport_world_reference
   utf8_text_file
   video_frame_sequence_extractor
   video_output
   video_scene_asset_binding
   video_scene_autosave
   video_scene_change_detector
   video_scene_list
   video_scene_persistence
   video_scene_preview_controller
   video_scene_timeline_editor
   video_scene_timeline_layout
   video_source_asset_resolver
   voice_asset_store
   voice_audio_buffer
   voice_line_player
   voice_parameters
   window_self_test
   windows_speech_provider
 )
  # WAV publication recovery exercises Win32 exclusive handles.
  if(NOT WIN32 AND test_name STREQUAL "hybrid_asset_pipeline")
   continue()
  endif()
  if(TARGET ${test_name}_test)
   continue()
  endif()
  if(test_name STREQUAL "audio_asset_importer" OR test_name STREQUAL "hybrid_audio_integration" OR test_name STREQUAL "speech_generation_service" OR test_name STREQUAL "hybrid_asset_pipeline" OR test_name STREQUAL "timeline_viewport" OR test_name STREQUAL "timeline_viewport_windows_video" OR test_name STREQUAL "windows_speech_provider" OR test_name STREQUAL "dialogue_voice" OR test_name STREQUAL "project_wav_dialogue_audio_source" OR test_name STREQUAL "dialogue_voice_generation_workflow" OR test_name STREQUAL "timeline_audio")
   add_executable(${test_name}_test Tests/${test_name}_test.cpp Source/Core/audio_optional_codec_decoder.cpp)
  else()
   add_executable(${test_name}_test Tests/${test_name}_test.cpp)
  endif()
  target_compile_features(${test_name}_test PRIVATE cxx_std_20)
  if(test_name STREQUAL "main_control_ids")
   # Reads main.cpp itself to find two controls sharing a command id.
   target_compile_definitions(${test_name}_test PRIVATE "MTB_MAIN_CPP=\"${CMAKE_CURRENT_SOURCE_DIR}/Source/AppShell/main.cpp\"")
  endif()
  if(test_name STREQUAL "clone_scene_find_job" OR test_name STREQUAL "clone_scene_preview")
   find_package(Threads REQUIRED)
   target_link_libraries(${test_name}_test PRIVATE Threads::Threads)
  endif()
  add_test(NAME ${test_name}_test COMMAND ${test_name}_test)
  mtb_keep_asserts(${test_name}_test)
 endforeach()
endif()

# One verified download for both the native runtime and the Qt editor.
if(WIN32)
 set(MTB_FFMPEG_ARCHIVE "" CACHE FILEPATH "Optional offline copy of ffmpeg-9.1-essentials_build.zip")
 add_custom_target(mtbstudiox_media
  COMMAND "${CMAKE_COMMAND}" "-Darchive=${MTB_FFMPEG_ARCHIVE}"
          "-Dcache=${CMAKE_CURRENT_BINARY_DIR}/codec-cache"
          "-Ddestination=$<TARGET_FILE_DIR:mtbstudiox_pro>"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/Source/Editor/bundle_ffmpeg.cmake"
  VERBATIM)
 add_dependencies(mtbstudiox_pro mtbstudiox_media)
endif()

# Optional Qt 6 editor (owner-approved 2026-12-14, see
# docs/CLAUDE_QT_GUI_HANDOFF.md). A separate executable over the same Core
# headers; OFF by default so the native runtime and all tests are unchanged.
option(MTB_BUILD_QT_EDITOR "Build the optional Qt 6 editor (MTBStudioX Editor.exe)" OFF)
if(MTB_BUILD_QT_EDITOR)
 add_subdirectory(Source/Editor)
 if(WIN32)
  target_sources(mtbstudiox_editor PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/AppShell/preview_host.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/Editor/preview_menu.cpp"
    "${CMAKE_CURRENT_BINARY_DIR}/alpine.rc")
  mtb_trace(mtbstudiox_editor)
  add_dependencies(mtbstudiox_editor mtbstudiox_pro)
 endif()
endif()

# Codex's focused profiler suite (2026-12-15), kept as Codex wrote it (strict
# warnings as errors); built with any BUILD_TESTING configuration.
if(BUILD_TESTING AND NOT TARGET blueprint_profiler_tests)
    add_executable(blueprint_profiler_tests
        Tests/blueprint_profiler_tests.cpp
    )
    target_compile_features(blueprint_profiler_tests PRIVATE cxx_std_20)
    target_include_directories(blueprint_profiler_tests PRIVATE Source/Core)
    if(MSVC)
        target_compile_options(blueprint_profiler_tests PRIVATE /W4 /WX /permissive-)
    else()
        target_compile_options(blueprint_profiler_tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror -pthread)
        find_package(Threads REQUIRED)
        target_link_libraries(blueprint_profiler_tests PRIVATE Threads::Threads)
    endif()
    mtb_keep_asserts(blueprint_profiler_tests)
    add_test(NAME blueprint_profiler_tests COMMAND blueprint_profiler_tests)
endif()

# Blueprint Studio shared Core regressions (Codex, 2026-12-15): debugger and
# profiler, execution hooks, versioned graph document, graph serialization;
# Stage 1 executor (Claude).
# Portable C++20 headers, so they build with any test configuration and run
# in the Windows smoke workflow as well as blueprint-cxx20.yml.
if(BUILD_TESTING)
 find_package(Threads REQUIRED)
 foreach(test_name blueprint_debugger_profiler blueprint_execution_hooks
                   blueprint_graph_document blueprint_graph_serialization blueprint_executor
                   blueprint_executor_errors blueprint_profiler_heat)
  add_executable(${test_name}_test Tests/${test_name}_test.cpp)
  target_compile_features(${test_name}_test PRIVATE cxx_std_20)
  target_link_libraries(${test_name}_test PRIVATE Threads::Threads)
  mtb_keep_asserts(${test_name}_test)
  add_test(NAME ${test_name}_test COMMAND ${test_name}_test)
  set_tests_properties(${test_name}_test PROPERTIES TIMEOUT 30)
 endforeach()
endif()

# Used by tools/WindowsRelease/verify_sync.py with a temporary seven-hour
# recording. Keep the test harness outside the shipping application.
option(MTB_BUILD_AV_PROBE "Build accelerated timeline sync probe" OFF)
if(MTB_BUILD_AV_PROBE)
 add_executable(mtb_av_soak tools/av_soak.cpp Source/Core/audio_optional_codec_decoder.cpp)
 target_compile_features(mtb_av_soak PRIVATE cxx_std_20)
 if(WIN32)
  target_compile_definitions(mtb_av_soak PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(mtb_av_soak PRIVATE windowscodecs ole32 uuid mfplat mfreadwrite mfuuid)
 endif()
endif()

# Trained agent and 3D preview regressions.
if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
  add_executable(agent_policy_test Tests/agent_policy_test.cpp)
  add_test(NAME agent_policy_test COMMAND agent_policy_test)
endif()
if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
  if(WIN32)
    add_executable(preview_host_test Tests/preview_host_test.cpp Source/AppShell/preview_host.cpp "${CMAKE_CURRENT_BINARY_DIR}/alpine.rc")
    target_compile_definitions(preview_host_test PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    mtb_trace(preview_host_test)
    target_link_libraries(preview_host_test PRIVATE user32 gdi32 ole32 windowscodecs)
    add_test(NAME preview_host_test COMMAND preview_host_test)
    set_tests_properties(preview_host_test PROPERTIES TIMEOUT 90)
    add_executable(game_preview_window_test Tests/game_preview_window_test.cpp "${CMAKE_CURRENT_BINARY_DIR}/alpine.rc")
    target_compile_definitions(game_preview_window_test PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    mtb_trace(game_preview_window_test)
    target_link_libraries(game_preview_window_test PRIVATE user32 gdi32 ole32 windowscodecs)
    add_test(NAME game_preview_window_test COMMAND game_preview_window_test)
    set_tests_properties(game_preview_window_test PROPERTIES TIMEOUT 30)
    add_executable(sparring_window_test Tests/sparring_window_test.cpp "${CMAKE_CURRENT_BINARY_DIR}/alpine.rc")
    mtb_trace(sparring_window_test)
    target_compile_definitions(sparring_window_test PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(sparring_window_test PRIVATE user32 gdi32 ole32 windowscodecs)
    add_test(NAME sparring_window_test COMMAND sparring_window_test)
    set_tests_properties(sparring_window_test PROPERTIES TIMEOUT 30)
  endif()
  add_executable(studio_scene_test Tests/studio_scene_test.cpp)
  if(WIN32)
    target_compile_definitions(studio_scene_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    mtb_trace(studio_scene_test)
  endif()
  add_test(NAME studio_scene_test COMMAND studio_scene_test)
  set_tests_properties(studio_scene_test PROPERTIES TIMEOUT 90)
  add_executable(alpine_trace_test Tests/alpine_trace_test.cpp)
  if(WIN32)
    target_compile_definitions(alpine_trace_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    mtb_trace(alpine_trace_test)
  endif()
  add_test(NAME alpine_trace_test COMMAND alpine_trace_test)
  set_tests_properties(alpine_trace_test PROPERTIES TIMEOUT 90)
  add_executable(alpine_renderer_test Tests/alpine_renderer_test.cpp)
  add_test(NAME alpine_renderer_test COMMAND alpine_renderer_test)
  add_executable(race_contact_test Tests/race_contact_test.cpp)
  add_test(NAME race_contact_test COMMAND race_contact_test)
  add_executable(game_preview_test Tests/game_preview_test.cpp)
  add_test(NAME game_preview_test COMMAND game_preview_test "${CMAKE_CURRENT_BINARY_DIR}")
  add_executable(train_defense ../studio_pipeline/train_defense.cpp)
  add_test(NAME defense_training_test COMMAND train_defense
    "${CMAKE_CURRENT_BINARY_DIR}/retrained.inc" "${CMAKE_CURRENT_BINARY_DIR}/defensive-demos.csv")
  add_test(NAME defense_tree_test COMMAND "${CMAKE_COMMAND}" -E compare_files --ignore-eol
    "${CMAKE_CURRENT_BINARY_DIR}/retrained.inc" "${CMAKE_CURRENT_SOURCE_DIR}/../studio_pipeline/defense_tree.inc")
  set_tests_properties(defense_tree_test PROPERTIES DEPENDS defense_training_test)
  add_executable(defense_test Tests/defense_test.cpp)
  add_test(NAME defense_test COMMAND defense_test)
  add_executable(train_pressure ../studio_pipeline/train_pressure.cpp)
  add_test(NAME pressure_training_test COMMAND train_pressure
    "${CMAKE_CURRENT_BINARY_DIR}/pressure.inc" "${CMAKE_CURRENT_BINARY_DIR}/pressure.csv")
  add_test(NAME pressure_scores_test COMMAND "${CMAKE_COMMAND}" -E compare_files --ignore-eol
    "${CMAKE_CURRENT_BINARY_DIR}/pressure.inc" "${CMAKE_CURRENT_SOURCE_DIR}/../studio_pipeline/pressure_scores.inc")
  set_tests_properties(pressure_scores_test PROPERTIES DEPENDS pressure_training_test)
  add_executable(difficulty_test Tests/difficulty_test.cpp)
  add_test(NAME difficulty_test COMMAND difficulty_test)
  add_executable(pressure_test Tests/pressure_test.cpp)
  add_test(NAME pressure_test COMMAND pressure_test)
  add_executable(palm_break_test Tests/palm_break_test.cpp)
  add_test(NAME palm_break_test COMMAND palm_break_test)
  add_executable(sparring_endurance_test Tests/sparring_endurance_test.cpp)
  add_test(NAME sparring_endurance_test COMMAND sparring_endurance_test)
  add_test(NAME player_learning_test COMMAND sparring_endurance_test --learn)
  add_test(NAME sparring_switch_test COMMAND sparring_endurance_test --switch)
  add_executable(player_memory_test Tests/player_memory_test.cpp)
  add_test(NAME player_memory_test COMMAND player_memory_test "${CMAKE_CURRENT_BINARY_DIR}")
  add_executable(sparring_test Tests/sparring_test.cpp)
  add_test(NAME sparring_test COMMAND sparring_test "${CMAKE_CURRENT_BINARY_DIR}")
  add_executable(live_session_test Tests/live_session_test.cpp)
  add_test(NAME live_session_test COMMAND live_session_test "${CMAKE_CURRENT_BINARY_DIR}")
  add_executable(lab_policy_test Tests/lab_policy_test.cpp)
  # A missing task ID must be rejected, never silently treated as combat.
  add_test(NAME lab_policy_test COMMAND lab_policy_test)
  set_tests_properties(lab_policy_test PROPERTIES WILL_FAIL TRUE)
  add_test(NAME combat_policy_test COMMAND lab_policy_test 1)
  add_test(NAME racing_policy_test COMMAND lab_policy_test 2)
  add_test(NAME npc_policy_test COMMAND lab_policy_test 3)
  foreach(check IN ITEMS
    agent_policy_test preview_host_test game_preview_window_test sparring_window_test studio_scene_test
    alpine_trace_test alpine_renderer_test race_contact_test game_preview_test
    train_defense defense_test train_pressure difficulty_test
    pressure_test palm_break_test sparring_endurance_test player_memory_test
    sparring_test live_session_test lab_policy_test)
    if(TARGET ${check})
      mtb_keep_asserts(${check})
    endif()
  endforeach()
endif()

# Keep the Windows Release inventory complete when new test files arrive.
# Runs last, after every block above has registered its tests (the Blueprint
# suites are registered below the old position of this check).
if(WIN32 AND MSVC AND BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 file(GLOB regression_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Tests/*_test.cpp")
 foreach(source IN LISTS regression_sources)
  get_filename_component(test_target "${source}" NAME_WE)
  if(NOT TARGET ${test_target} OR NOT TEST ${test_target})
   message(FATAL_ERROR "Missing Windows regression registration for ${source}")
  endif()
  mtb_keep_asserts(${test_target})
 endforeach()
endif()
