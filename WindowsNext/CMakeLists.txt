cmake_minimum_required(VERSION 3.21)
project(MTBStudioXNext LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
# Required: fail the configure step rather than silently use an older standard.
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(WIN32)
add_executable(mtbstudiox_pro WIN32 Source/AppShell/main.cpp)
target_compile_definitions(mtbstudiox_pro PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(mtbstudiox_pro PRIVATE user32 gdi32 shell32 ole32 uuid dxgi d3d12 psapi windowscodecs comdlg32 d3dcompiler dbghelp winmm sapi)
target_sources(mtbstudiox_pro PRIVATE Source/Core/audio_optional_codec_decoder.cpp)
# MTB LSR Pro, compiled into the app (same runtime library as main.cpp) for
# the graphics quality session (Core/mtb_graphics_quality_session.hpp).
target_sources(mtbstudiox_pro PRIVATE Source/Core/mtb_fsr_provider.cpp Source/Core/mtb_fidelityfx_upscaler.cpp)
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
 # FFmpeg launch path against a stand-in ffmpeg (Tests/support/fake_ffmpeg.cpp).
 add_executable(fake_ffmpeg Tests/support/fake_ffmpeg.cpp)
 add_executable(clone_ffmpeg_process_test Tests/clone_ffmpeg_process_test.cpp)
 target_compile_features(clone_ffmpeg_process_test PRIVATE cxx_std_20)
 add_dependencies(clone_ffmpeg_process_test fake_ffmpeg)
 add_test(NAME clone_ffmpeg_process_test COMMAND clone_ffmpeg_process_test $<TARGET_FILE:fake_ffmpeg>)
 set_tests_properties(clone_ffmpeg_process_test PROPERTIES TIMEOUT 120)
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
 add_executable(lsr_path_reference_test Tests/lsr_path_reference_test.cpp)
 add_test(NAME lsr_path_reference_test COMMAND lsr_path_reference_test)
endif()

# Render graph scheduling and its DX12 adapter. In the default suite so CI builds both.
if(BUILD_TESTING)
 add_executable(lsr_render_graph_test Tests/lsr_render_graph_test.cpp)
 add_test(NAME lsr_render_graph_test COMMAND lsr_render_graph_test)
 if(WIN32)
  # Real D3D12 queues on WARP (software adapter; no hardware or timing claim).
  add_executable(dx12_render_graph_test Tests/dx12_render_graph_test.cpp)
  target_compile_definitions(dx12_render_graph_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(dx12_render_graph_test PRIVATE d3d12 dxgi)
  add_test(NAME dx12_render_graph_test COMMAND dx12_render_graph_test)
  set_tests_properties(dx12_render_graph_test PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
 endif()
endif()

# Path-tracing CPU reference components (BVH; dielectric, GGX and MIS).
# Verified baselines for repairing the Gemini path-tracing drafts by component.
if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(lsr_path_bvh_test Tests/lsr_path_bvh_test.cpp)
 add_test(NAME lsr_path_bvh_test COMMAND lsr_path_bvh_test)
 add_executable(lsr_path_bsdf_test Tests/lsr_path_bsdf_test.cpp)
 add_test(NAME lsr_path_bsdf_test COMMAND lsr_path_bsdf_test)
 add_executable(lsr_temporal_history_test Tests/lsr_temporal_history_test.cpp)
 add_test(NAME lsr_temporal_history_test COMMAND lsr_temporal_history_test)
 add_executable(hdr_output_test Tests/hdr_output_test.cpp)
 add_test(NAME hdr_output_test COMMAND hdr_output_test)
 add_executable(hdr_display_policy_test Tests/hdr_display_policy_test.cpp)
 add_test(NAME hdr_display_policy_test COMMAND hdr_display_policy_test)
 # Opt-in HDR10 preview steps: 8-bit -> 10-bit probe -> HDR10 or back (portable).
 add_executable(hdr_preview_switch_test Tests/hdr_preview_switch_test.cpp)
 add_test(NAME hdr_preview_switch_test COMMAND hdr_preview_switch_test)
 if(WIN32)
  # Real DXGI swap chain on WARP; CI has no HDR display (no hardware claim).
  add_executable(dx12_hdr_output_probe_test Tests/dx12_hdr_output_probe_test.cpp)
  target_compile_definitions(dx12_hdr_output_probe_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(dx12_hdr_output_probe_test PRIVATE d3d12 dxgi user32)
  add_test(NAME dx12_hdr_output_probe_test COMMAND dx12_hdr_output_probe_test)
  set_tests_properties(dx12_hdr_output_probe_test PROPERTIES SKIP_RETURN_CODE 77)
  # 8-bit and 10-bit preview back buffers and the sprite PSO formats (WARP).
  add_executable(dx12_viewport_format_test Tests/dx12_viewport_format_test.cpp)
  target_compile_definitions(dx12_viewport_format_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(dx12_viewport_format_test PRIVATE d3d12 dxgi d3dcompiler user32)
  add_test(NAME dx12_viewport_format_test COMMAND dx12_viewport_format_test)
  set_tests_properties(dx12_viewport_format_test PROPERTIES SKIP_RETURN_CODE 77)
  # GPU HDR10 encode pass against the CPU reference in hdr_output.hpp (WARP).
  add_executable(dx12_hdr_encode_pass_test Tests/dx12_hdr_encode_pass_test.cpp)
  target_compile_definitions(dx12_hdr_encode_pass_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(dx12_hdr_encode_pass_test PRIVATE d3d12 dxgi d3dcompiler user32)
  add_test(NAME dx12_hdr_encode_pass_test COMMAND dx12_hdr_encode_pass_test)
  set_tests_properties(dx12_hdr_encode_pass_test PROPERTIES SKIP_RETURN_CODE 77)

  add_executable(dx12_hdr_scene_frame_test Tests/dx12_hdr_scene_frame_test.cpp)
  target_compile_definitions(dx12_hdr_scene_frame_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(dx12_hdr_scene_frame_test PRIVATE d3d12 dxgi d3dcompiler user32)
  add_test(NAME dx12_hdr_scene_frame_test COMMAND dx12_hdr_scene_frame_test)
  set_tests_properties(dx12_hdr_scene_frame_test PROPERTIES SKIP_RETURN_CODE 77)

  # Sprites through the scene frame: sRGB texels decoded to linear light,
  # blended there and encoded to HDR10 (WARP; no HDR display or AMD hardware).
  add_executable(dx12_hdr_sprite_frame_test Tests/dx12_hdr_sprite_frame_test.cpp)
  target_compile_definitions(dx12_hdr_sprite_frame_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(dx12_hdr_sprite_frame_test PRIVATE d3d12 dxgi d3dcompiler user32)
  add_test(NAME dx12_hdr_sprite_frame_test COMMAND dx12_hdr_sprite_frame_test)
  set_tests_properties(dx12_hdr_sprite_frame_test PROPERTIES SKIP_RETURN_CODE 77)
  # CharacterPreview in HDR mode: stage and character frames through the scene
  # frame into a 10-bit viewport, resize, refusals (WARP; not hardware).
  add_executable(dx12_character_preview_hdr_test Tests/dx12_character_preview_hdr_test.cpp)
  target_compile_definitions(dx12_character_preview_hdr_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(dx12_character_preview_hdr_test PRIVATE d3d12 dxgi d3dcompiler user32)
  add_test(NAME dx12_character_preview_hdr_test COMMAND dx12_character_preview_hdr_test)
  set_tests_properties(dx12_character_preview_hdr_test PROPERTIES SKIP_RETURN_CODE 77)
 endif()
endif()

# Fence-keyed GPU resource retirement that hands allocations back to the
# existing UMA ledger. Ordering rules run everywhere; the DX12 test drives a
# real fence on WARP (no hardware claim).
if(BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 add_executable(gpu_fence_retirement_test Tests/gpu_fence_retirement_test.cpp)
 add_test(NAME gpu_fence_retirement_test COMMAND gpu_fence_retirement_test)
 if(WIN32)
  add_executable(gpu_fence_retirement_dx12_test Tests/gpu_fence_retirement_dx12_test.cpp)
  target_compile_definitions(gpu_fence_retirement_dx12_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(gpu_fence_retirement_dx12_test PRIVATE d3d12 dxgi)
  add_test(NAME gpu_fence_retirement_dx12_test COMMAND gpu_fence_retirement_dx12_test)
  set_tests_properties(gpu_fence_retirement_dx12_test PROPERTIES SKIP_RETURN_CODE 77)
 endif()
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

# Windows-only: the recording publish path it covers is Win32 (AppShell/recording_publish.hpp).
if(BUILD_TESTING AND MTB_FULL_TEST_SUITE AND WIN32)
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
   audio_stream_buffer_threads
   audio_waveform
   av_drift_monitor
   backend_registry
   blueprint_event_cascade
   blueprint_event_scheduler_safety
   blueprint_event_subscription_identity
   blueprint_execution_context
   blueprint_execution_context_regression
   blueprint_execution_queue
   blueprint_execution_validation_capacity
   blueprint_flow_budget_unlimited
   blueprint_flow_control_switch_loop_gate
   blueprint_flow_registration
   blueprint_graph_scheduler
   blueprint_node_registry
   blueprint_node_registry_regression
   blueprint_runtime_breakpoint_budget
   blueprint_runtime_executor_pause
   blueprint_runtime_executor_tick_limit
   blueprint_scheduler_unknown_graph
   build_info
   capabilities
   character_animation_persistence
   character_generation
   character_model
   character_model_load_edge
   character_skeleton
   character_skeleton_persistence
   character_voice_assignment
   clone_audio_asset_importer
   clone_media_asset_importer
   clone_mode_workspace
   clone_recovery_manager
   clone_recovery_workflow
   clone_scene_find_job
   clone_scene_model
   clone_scene_panel
   clone_scene_preview
   clone_source_importer
   clone_source_importer_boundary
   clone_staging_budget
   clone_workspace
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
   fighting_config_sign
   fighting_hit_report
   fighting_input_buffer_fuzz
   fighting_knockback
   fighting_knockback_fuzz
   fighting_match_soak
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
   media_timeline_asset_kind
   media_timeline_audio_sync
   media_timeline_av_sync
   media_timeline_clipboard
   media_timeline_command_dispatcher
   media_timeline_drag_controller
   media_timeline_edit_history
   media_timeline_editing
   media_timeline_image_sync
   media_timeline_mixer_sink
   media_timeline_playback
   media_timeline_selection
   media_timeline_shortcuts
   media_timeline_snap_grid
   media_timeline_subtitle_sync
   media_timeline_transport
   media_timeline_video_sync
   media_timeline_viewport
   media_timeline_waveform
   mp4_audio_timing
   mtb_crc32
   mtb_fnv1a
   panel_layout
   panel_sections
   parallax_rig
   path_within
   physics_character_cancel
   physics_provider_exception
   platformer_ability_timing
   platformer_controller_rounding
   play_camera
   play_camera_bounds
   play_camera_fuzz
   play_exit_gesture
   play_hurt_feedback
   play_input_map
   play_view_fit
   processing_stats
   project_asset_removal
   project_video_asset_resolver
   project_wav_dialogue_audio_source
   recording_space
   settings
   sim_make_ai_policy
   sim_make_asset_browser
   sim_make_asset_catalog
   sim_make_character_model_import
   sim_make_runtime
   sound_event_import_overwrite
   speech_generation_service
   sprite_atlas
   sprite_character_set
   sprite_face_toward
   sprite_frame_timing
   sprite_playback
   stage_background
   stage_camera_transition_cancel
   stage_ceiling_landing
   stage_checkpoint_rollback
   stage_collision_resolve_fuzz
   stage_config
   stage_edit_history_edge
   stage_editor_document
   stage_editor_runtime_bridge
   stage_runtime_bridge_relative
   stage_effects_capacity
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
   stage_hazard_cycle_timing
   stage_door_timing
   stage_platform_timing
   stage_physics_basic
   stage_physics_step_failure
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
   survival_bridge_direct
   survival_bridge_motion
   survival_inventory_fuzz
   survival_play
   survival_play_edge
   survival_play_soak
   survival_stalker_give_up
   survival_stalker_sight
   survival_tank_axes
   survival_stick_radial
   survival_wall_contact
   survival_embedded_escape
   survival_won_input
   theme
   timeline_audio
   timeline_edit
   timeline_viewport
   timeline_viewport_shared_decoder
   timeline_viewport_windows_video
   transport_transit
   transport_transit_backlog
   transport_world
   transport_world_reference
   utf8_text_file
   video_frame_sequence_extractor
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
  if(TARGET ${test_name}_test)
   continue()
  endif()
  # Win32-only recording publish path (AppShell/recording_publish.hpp).
  if(NOT WIN32 AND test_name STREQUAL "hybrid_asset_pipeline")
   continue()
  endif()
  if(test_name STREQUAL "audio_asset_importer" OR test_name STREQUAL "hybrid_audio_integration" OR test_name STREQUAL "sound_event_import_overwrite" OR test_name STREQUAL "speech_generation_service" OR test_name STREQUAL "hybrid_asset_pipeline" OR test_name STREQUAL "timeline_viewport_windows_video" OR test_name STREQUAL "windows_speech_provider" OR test_name STREQUAL "dialogue_voice" OR test_name STREQUAL "project_wav_dialogue_audio_source" OR test_name STREQUAL "dialogue_voice_generation_workflow" OR test_name STREQUAL "timeline_audio" OR test_name STREQUAL "timeline_viewport" OR test_name STREQUAL "clone_audio_asset_importer")
   add_executable(${test_name}_test Tests/${test_name}_test.cpp Source/Core/audio_optional_codec_decoder.cpp)
  else()
   add_executable(${test_name}_test Tests/${test_name}_test.cpp)
  endif()
  target_compile_features(${test_name}_test PRIVATE cxx_std_20)
  if(test_name STREQUAL "main_control_ids")
   # Reads main.cpp itself to find two controls sharing a command id.
   target_compile_definitions(${test_name}_test PRIVATE "MTB_MAIN_CPP=\"${CMAKE_CURRENT_SOURCE_DIR}/Source/AppShell/main.cpp\"")
  endif()
  if(test_name STREQUAL "audio_stream_buffer_threads" OR test_name STREQUAL "clone_scene_find_job" OR test_name STREQUAL "clone_scene_preview")
   find_package(Threads REQUIRED)
   target_link_libraries(${test_name}_test PRIVATE Threads::Threads)
  endif()
  add_test(NAME ${test_name}_test COMMAND ${test_name}_test)
  mtb_keep_asserts(${test_name}_test)
 endforeach()
endif()

# Optional Qt 6 editor (owner-approved 2026-12-14, see
# docs/CLAUDE_QT_GUI_HANDOFF.md). A separate executable over the same Core
# headers; OFF by default so the native runtime and all tests are unchanged.
option(MTB_BUILD_QT_EDITOR "Build the optional Qt 6 editor (MTBStudioX Editor.exe)" OFF)
if(MTB_BUILD_QT_EDITOR)
 add_subdirectory(Source/Editor)
endif()

# Clone Mode filesystem folder creation regression.
if(BUILD_TESTING AND NOT TARGET clone_folder_manager_test)
 add_executable(clone_folder_manager_test Tests/clone_folder_manager_test.cpp)
 target_compile_features(clone_folder_manager_test PRIVATE cxx_std_20)
 add_test(NAME clone_folder_manager_test COMMAND clone_folder_manager_test)
endif()

if(BUILD_TESTING AND NOT TARGET clone_working_file_store_test)
 add_executable(clone_working_file_store_test Tests/clone_working_file_store_test.cpp)
 target_compile_features(clone_working_file_store_test PRIVATE cxx_std_20)
 add_test(NAME clone_working_file_store_test COMMAND clone_working_file_store_test)
endif()

# Link/junction redirection, stale partials, concurrent no-replace publication
# and failure cleanup. Set MTB_TEST_NTFS_JUNCTION=1 to include the NTFS case.
if(BUILD_TESTING AND NOT TARGET clone_working_file_store_safety_test)
 add_executable(clone_working_file_store_safety_test Tests/clone_working_file_store_safety_test.cpp)
 target_compile_features(clone_working_file_store_safety_test PRIVATE cxx_std_20)
 find_package(Threads REQUIRED)
 target_link_libraries(clone_working_file_store_safety_test PRIVATE Threads::Threads)
 add_test(NAME clone_working_file_store_safety_test COMMAND clone_working_file_store_safety_test)
endif()

# Permission guard and project analyzer: root overlap (case, separators, dot
# segments, filesystem roots), online/AI consent, links, licence notices and
# workspace transitions.
if(BUILD_TESTING AND NOT TARGET clone_project_analyzer_test)
 add_executable(clone_project_analyzer_test Tests/clone_project_analyzer_test.cpp)
 target_compile_features(clone_project_analyzer_test PRIVATE cxx_std_20)
 add_test(NAME clone_project_analyzer_test COMMAND clone_project_analyzer_test)
endif()

if(BUILD_TESTING AND NOT TARGET clone_output_publisher_test)
 add_executable(clone_output_publisher_test Tests/clone_output_publisher_test.cpp)
 target_compile_features(clone_output_publisher_test PRIVATE cxx_std_20)
 add_test(NAME clone_output_publisher_test COMMAND clone_output_publisher_test)
endif()

if(BUILD_TESTING AND NOT TARGET clone_pipeline_test)
 add_executable(clone_pipeline_test Tests/clone_pipeline_test.cpp)
 target_compile_features(clone_pipeline_test PRIVATE cxx_std_20)
 add_test(NAME clone_pipeline_test COMMAND clone_pipeline_test)
endif()

if(BUILD_TESTING AND NOT TARGET clone_video_output_validator_test)
 add_executable(clone_video_output_validator_test Tests/clone_video_output_validator_test.cpp)
 target_compile_features(clone_video_output_validator_test PRIVATE cxx_std_20)
 add_test(NAME clone_video_output_validator_test COMMAND clone_video_output_validator_test)
endif()

if(BUILD_TESTING AND NOT TARGET clone_ffmpeg_video_provider_test)
 add_executable(clone_ffmpeg_video_provider_test Tests/clone_ffmpeg_video_provider_test.cpp)
 target_compile_features(clone_ffmpeg_video_provider_test PRIVATE cxx_std_20)
 add_test(NAME clone_ffmpeg_video_provider_test COMMAND clone_ffmpeg_video_provider_test)
endif()

if(BUILD_TESTING AND NOT TARGET clone_ffmpeg_pipeline_test)
 add_executable(clone_ffmpeg_pipeline_test Tests/clone_ffmpeg_pipeline_test.cpp)
 target_compile_features(clone_ffmpeg_pipeline_test PRIVATE cxx_std_20)
 add_test(NAME clone_ffmpeg_pipeline_test COMMAND clone_ffmpeg_pipeline_test)
endif()

if(BUILD_TESTING AND NOT TARGET clone_frame_sequence_store_test)
 add_executable(clone_frame_sequence_store_test Tests/clone_frame_sequence_store_test.cpp)
 target_compile_features(clone_frame_sequence_store_test PRIVATE cxx_std_20)
 add_test(NAME clone_frame_sequence_store_test COMMAND clone_frame_sequence_store_test)
endif()

if(BUILD_TESTING AND NOT TARGET clone_frame_timeline_sink_test)
 add_executable(clone_frame_timeline_sink_test Tests/clone_frame_timeline_sink_test.cpp)
 target_compile_features(clone_frame_timeline_sink_test PRIVATE cxx_std_20)
 add_test(NAME clone_frame_timeline_sink_test COMMAND clone_frame_timeline_sink_test)
endif()

if(BUILD_TESTING AND NOT TARGET clone_filesystem_source_reader_test)
 add_executable(clone_filesystem_source_reader_test Tests/clone_filesystem_source_reader_test.cpp)
 target_compile_features(clone_filesystem_source_reader_test PRIVATE cxx_std_20)
 add_test(NAME clone_filesystem_source_reader_test COMMAND clone_filesystem_source_reader_test)
endif()

if(BUILD_TESTING AND NOT TARGET clone_source_scanner_test)
 add_executable(clone_source_scanner_test Tests/clone_source_scanner_test.cpp)
 target_compile_features(clone_source_scanner_test PRIVATE cxx_std_20)
 add_test(NAME clone_source_scanner_test COMMAND clone_source_scanner_test)
endif()

if(BUILD_TESTING AND NOT TARGET clone_media_processor_registry_test)
 add_executable(clone_media_processor_registry_test Tests/clone_media_processor_registry_test.cpp)
 target_compile_features(clone_media_processor_registry_test PRIVATE cxx_std_20)
 add_test(NAME clone_media_processor_registry_test COMMAND clone_media_processor_registry_test)
endif()

if(BUILD_TESTING AND NOT TARGET clone_media_output_budget_test)
 add_executable(clone_media_output_budget_test Tests/clone_media_output_budget_test.cpp)
 target_compile_features(clone_media_output_budget_test PRIVATE cxx_std_20)
 add_test(NAME clone_media_output_budget_test COMMAND clone_media_output_budget_test)
endif()

if(BUILD_TESTING AND NOT TARGET clone_streaming_media_processor_test)
 add_executable(clone_streaming_media_processor_test Tests/clone_streaming_media_processor_test.cpp)
 target_compile_features(clone_streaming_media_processor_test PRIVATE cxx_std_20)
 add_test(NAME clone_streaming_media_processor_test COMMAND clone_streaming_media_processor_test)
endif()

if(BUILD_TESTING AND NOT TARGET clone_filesystem_stream_reader_test)
 add_executable(clone_filesystem_stream_reader_test Tests/clone_filesystem_stream_reader_test.cpp)
 target_compile_features(clone_filesystem_stream_reader_test PRIVATE cxx_std_20)
 add_test(NAME clone_filesystem_stream_reader_test COMMAND clone_filesystem_stream_reader_test)
endif()

if(BUILD_TESTING AND NOT TARGET clone_streaming_file_job_test)
 add_executable(clone_streaming_file_job_test Tests/clone_streaming_file_job_test.cpp)
 target_compile_features(clone_streaming_file_job_test PRIVATE cxx_std_20)
 add_test(NAME clone_streaming_file_job_test COMMAND clone_streaming_file_job_test)
endif()

if(BUILD_TESTING AND NOT TARGET kokoro_provider_contract_test)
 add_executable(kokoro_provider_contract_test Tests/kokoro_provider_contract_test.cpp)
 target_compile_features(kokoro_provider_contract_test PRIVATE cxx_std_20)
 add_test(NAME kokoro_provider_contract_test COMMAND kokoro_provider_contract_test)
endif()

if(BUILD_TESTING AND NOT TARGET kokoro_speech_provider_test)
 add_executable(kokoro_speech_provider_test Tests/kokoro_speech_provider_test.cpp Source/Core/audio_optional_codec_decoder.cpp)
 target_compile_features(kokoro_speech_provider_test PRIVATE cxx_std_20)
 add_test(NAME kokoro_speech_provider_test COMMAND kokoro_speech_provider_test)
endif()

if(BUILD_TESTING AND NOT TARGET kokoro_worker_process_test)
 add_executable(kokoro_worker_process_test Tests/kokoro_worker_process_test.cpp Source/Core/audio_optional_codec_decoder.cpp)
 target_compile_features(kokoro_worker_process_test PRIVATE cxx_std_20)
 add_test(NAME kokoro_worker_process_test COMMAND kokoro_worker_process_test)
endif()

if(BUILD_TESTING AND NOT TARGET generated_audio_asset_commit_test)
 add_executable(generated_audio_asset_commit_test Tests/generated_audio_asset_commit_test.cpp Source/Core/audio_optional_codec_decoder.cpp)
 target_compile_features(generated_audio_asset_commit_test PRIVATE cxx_std_20)
 add_test(NAME generated_audio_asset_commit_test COMMAND generated_audio_asset_commit_test)
endif()

if(BUILD_TESTING AND NOT TARGET kokoro_async_synthesis_job_test)
 add_executable(kokoro_async_synthesis_job_test Tests/kokoro_async_synthesis_job_test.cpp)
 target_compile_features(kokoro_async_synthesis_job_test PRIVATE cxx_std_20)
 add_test(NAME kokoro_async_synthesis_job_test COMMAND kokoro_async_synthesis_job_test)
endif()

# Blueprint Studio shared Core debugger/profiler regression coverage.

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
# Stage 1 executor and the project runtime the native app plays (Claude).
# Portable C++20 headers, so they build with any test configuration and run
# in the Windows smoke workflow as well as blueprint-cxx20.yml.
if(BUILD_TESTING)
 find_package(Threads REQUIRED)
 foreach(test_name blueprint_debugger_profiler blueprint_execution_hooks
                  blueprint_graph_document blueprint_graph_serialization
                  blueprint_graph_validation_scale blueprint_executor
                  blueprint_executor_errors blueprint_profiler_heat
                  blueprint_project_runtime stage_blueprint_play blueprint_edit_history
                   blueprint_clipboard blueprint_node_search blueprint_selection
                   blueprint_pin_watch)
  add_executable(${test_name}_test Tests/${test_name}_test.cpp)
  target_compile_features(${test_name}_test PRIVATE cxx_std_20)
  target_link_libraries(${test_name}_test PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
  mtb_keep_asserts(${test_name}_test)
  add_test(NAME ${test_name}_test COMMAND ${test_name}_test)
  set_tests_properties(${test_name}_test PROPERTIES TIMEOUT 30)
 endforeach()
 # Generated C++ against the interpreter: a small tool writes the C++ for every
 # graph in Tests/native_blueprint_graphs.hpp, and the test compiles and runs it.
 add_executable(native_blueprint_generate Tests/native_blueprint_generate.cpp)
 target_compile_features(native_blueprint_generate PRIVATE cxx_std_20)
 target_link_libraries(native_blueprint_generate PRIVATE Threads::Threads)
 set(native_blueprint_dir "${CMAKE_CURRENT_BINARY_DIR}/native_blueprints")
 file(MAKE_DIRECTORY "${native_blueprint_dir}")
 add_custom_command(OUTPUT "${native_blueprint_dir}/native_blueprint_generated.inc" "${native_blueprint_dir}/sample/sample.cpp"
  COMMAND native_blueprint_generate "${native_blueprint_dir}/native_blueprint_generated.inc" "${native_blueprint_dir}/sample"
  DEPENDS native_blueprint_generate VERBATIM)
 add_executable(native_blueprint_parity_test Tests/native_blueprint_parity_test.cpp
  "${native_blueprint_dir}/native_blueprint_generated.inc")
 target_compile_features(native_blueprint_parity_test PRIVATE cxx_std_20)
 target_include_directories(native_blueprint_parity_test PRIVATE Source/AppShell "${native_blueprint_dir}")
 target_link_libraries(native_blueprint_parity_test PRIVATE Threads::Threads)
 if(MSVC)
  target_compile_options(native_blueprint_parity_test PRIVATE /bigobj)
 endif()
 mtb_keep_asserts(native_blueprint_parity_test)
 add_test(NAME native_blueprint_parity_test COMMAND native_blueprint_parity_test)
 set_tests_properties(native_blueprint_parity_test PROPERTIES TIMEOUT 120)
 # One of those graphs as a library, loaded the way the native app loads it.
 add_custom_target(native_blueprint_sources DEPENDS "${native_blueprint_dir}/native_blueprint_generated.inc")
 add_dependencies(native_blueprint_parity_test native_blueprint_sources)
 add_library(native_blueprint_sample MODULE "${native_blueprint_dir}/sample/sample.cpp")
 add_dependencies(native_blueprint_sample native_blueprint_sources)
 target_compile_features(native_blueprint_sample PRIVATE cxx_std_20)
 target_compile_definitions(native_blueprint_sample PRIVATE MTB_BLUEPRINT_LIBRARY)
 target_include_directories(native_blueprint_sample PRIVATE Source/AppShell)
 add_executable(native_blueprint_library_test Tests/native_blueprint_library_test.cpp)
 target_compile_features(native_blueprint_library_test PRIVATE cxx_std_20)
 target_link_libraries(native_blueprint_library_test PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
 add_dependencies(native_blueprint_library_test native_blueprint_sample)
 mtb_keep_asserts(native_blueprint_library_test)
 add_test(NAME native_blueprint_library_test COMMAND native_blueprint_library_test
  $<TARGET_FILE:native_blueprint_sample> "${native_blueprint_dir}/sample")
 set_tests_properties(native_blueprint_library_test PROPERTIES TIMEOUT 60)
 # Blueprint Core suites that arrive later (issue #14 reports eight whose
 # sources are not in the repository yet) are built and run as soon as their
 # Tests/blueprint_*_test.cpp or *_tests.cpp file is committed; no edit here is
 # needed. Nothing is registered for a suite whose file is missing.
 file(GLOB blueprint_suites CONFIGURE_DEPENDS Tests/blueprint_*_test.cpp Tests/blueprint_*_tests.cpp)
 set(blueprint_targets native_blueprint_parity_test native_blueprint_library_test stage_blueprint_play_test)
 foreach(source IN LISTS blueprint_suites)
  get_filename_component(suite "${source}" NAME_WE)
  if(NOT TARGET ${suite})
   message(STATUS "Blueprint suite found: ${suite}")
   add_executable(${suite} "${source}")
   target_compile_features(${suite} PRIVATE cxx_std_20)
   target_include_directories(${suite} PRIVATE Source/Core)
   target_link_libraries(${suite} PRIVATE Threads::Threads)
   mtb_keep_asserts(${suite})
   add_test(NAME ${suite} COMMAND ${suite})
   set_tests_properties(${suite} PROPERTIES TIMEOUT 60)
  endif()
  list(APPEND blueprint_targets ${suite})
 endforeach()
 # Builds every Blueprint suite, present and future (used by the CI workflows).
 add_custom_target(mtb_blueprint_tests DEPENDS ${blueprint_targets})
endif()

# Optional AMD and Ryzen AI providers. Without their SDKs each one reports that
# it is unavailable and its caller uses the CPU route; none pretends to run.
add_library(mtb_accelerators STATIC
 Source/Core/mtb_fsr_provider.cpp
 Source/Core/mtb_fidelityfx_upscaler.cpp
 Source/Core/mtb_hip_compute_provider.cpp
 Source/Core/mtb_mtbx_hip_physics.cpp
 Source/Core/mtb_onnx_cpu_npu_adapter.cpp
 Source/Core/mtb_onnx_artifact_verifier.cpp
 Source/Core/mtb_ryzen_ai_provider_preflight.cpp)
target_include_directories(mtb_accelerators PUBLIC Source/Core)
target_compile_features(mtb_accelerators PUBLIC cxx_std_20)
if(WIN32)
 target_link_libraries(mtb_accelerators PUBLIC d3d12 dxgi bcrypt)
 # Model files are checked with the hashing built into Windows.
 target_compile_definitions(mtb_accelerators PUBLIC MTB_ENABLE_MODEL_SHA256=1)
endif()
# Opt-in AMD FSR / FidelityFX SDK 2.x upscaler binding (Windows only). Point
# MTB_FIDELITYFX_SDK_DIR at a checkout of
# github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK (its Kits/FidelityFX
# folder holds the headers and the signed DLLs). The DLLs are loaded at run
# time from the application folder; without them LSR keeps its CPU path.
option(MTB_ENABLE_FIDELITYFX_SDK "Bind MTB LSR Pro to the AMD FidelityFX SDK 2.x upscaler" OFF)
set(MTB_FIDELITYFX_SDK_DIR "" CACHE PATH "FidelityFX SDK checkout (contains Kits/FidelityFX)")
set(MTB_FIDELITYFX_DLLS)
if(MTB_ENABLE_FIDELITYFX_SDK)
 if(NOT WIN32)
  message(FATAL_ERROR "MTB_ENABLE_FIDELITYFX_SDK needs Windows (D3D12).")
 endif()
 set(mtb_ffx_kit "${MTB_FIDELITYFX_SDK_DIR}/Kits/FidelityFX")
 if(NOT EXISTS "${mtb_ffx_kit}/api/include/ffx_api.h" OR NOT EXISTS "${mtb_ffx_kit}/upscalers/include/ffx_upscale.h")
  message(FATAL_ERROR "MTB_FIDELITYFX_SDK_DIR='${MTB_FIDELITYFX_SDK_DIR}' has no Kits/FidelityFX api/upscaler headers.")
 endif()
 foreach(dll amd_fidelityfx_loader_dx12.dll amd_fidelityfx_upscaler_dx12.dll)
  if(NOT EXISTS "${mtb_ffx_kit}/signedbin/${dll}")
   message(FATAL_ERROR "FidelityFX SDK is missing signedbin/${dll}.")
  endif()
  list(APPEND MTB_FIDELITYFX_DLLS "${mtb_ffx_kit}/signedbin/${dll}")
 endforeach()
 foreach(target_name mtb_accelerators mtbstudiox_pro)
  if(TARGET ${target_name})
   target_include_directories(${target_name} SYSTEM PRIVATE "${mtb_ffx_kit}/api/include" "${mtb_ffx_kit}/upscalers/include")
   target_compile_definitions(${target_name} PRIVATE MTB_ENABLE_FIDELITYFX_SDK=1)
  endif()
 endforeach()
 if(TARGET mtbstudiox_pro)
  add_custom_command(TARGET mtbstudiox_pro POST_BUILD
   COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${MTB_FIDELITYFX_DLLS} "$<TARGET_FILE_DIR:mtbstudiox_pro>")
 endif()
 message(STATUS "FidelityFX SDK upscaler binding: ON (${mtb_ffx_kit})")
endif()

# Point these at an installed SDK to build the real providers.
set(MTB_ONNXRUNTIME_ROOT "" CACHE PATH "ONNX Runtime SDK folder (include/ and lib/)")
if(MTB_ONNXRUNTIME_ROOT)
 find_path(MTB_ONNX_INCLUDE onnxruntime_cxx_api.h REQUIRED NO_DEFAULT_PATH
  PATHS "${MTB_ONNXRUNTIME_ROOT}/include" "${MTB_ONNXRUNTIME_ROOT}/include/onnxruntime")
 find_library(MTB_ONNX_LIBRARY onnxruntime REQUIRED NO_DEFAULT_PATH PATHS "${MTB_ONNXRUNTIME_ROOT}/lib")
 target_include_directories(mtb_accelerators SYSTEM PUBLIC "${MTB_ONNX_INCLUDE}")
 target_link_libraries(mtb_accelerators PUBLIC "${MTB_ONNX_LIBRARY}")
 target_compile_definitions(mtb_accelerators PUBLIC MTB_ENABLE_ONNX_CPU=1)
endif()

if(BUILD_TESTING)
 foreach(test_name
   audio_stream_finished_upsample
   fps_camera_clearance
   fps_campaign_checkpoint_codec
   fps_campaign_checkpoint_file
   fps_campaign_progress
   fps_equipment_inventory
   fps_local_input_router
   fps_movement_provider
   fps_npc_behavior
   fps_player_checkpoint_file
   fps_player_checkpoint
   fps_player_controller
   fps_player_vitals
   fps_play
   fps_runtime_checkpoint_file
   fps_runtime_session_checkpoint
   fps_session_checkpoint_file
   fps_split_screen_roster
   fps_viewport_scale_policy
   mtb_gpu_memory_pressure
   mtb_npu_tensor_inference
   mtb_quality_governor
   mtb_raytracing_capabilities
   mtb_uma_memory_manager
   platformer_physics_prepare_transaction
   stage_effects_atomic_damage
   voice_dialogue_asset_restore
   voice_dialogue_document_codec
   voice_dialogue_document
   voice_dialogue_project_stream
   voice_dialogue_transport
   voice_generation_cache_boundary
   voice_generation_queue_shutdown
   voice_persistent_asset_paths
   voice_pipeline_foundations
   voice_provider_kind_validation
   voice_speech_api_coexistence
   voice_wav_riff_boundary)
  add_executable(${test_name}_test Tests/${test_name}_test.cpp)
  target_include_directories(${test_name}_test PRIVATE Source/Core)
  target_link_libraries(${test_name}_test PRIVATE Threads::Threads)
  add_test(NAME ${test_name}_test COMMAND ${test_name}_test)
  mtb_keep_asserts(${test_name}_test)
 endforeach()
 foreach(test_name
   hybrid_asset_pipeline_generation)
  add_executable(${test_name}_test Tests/${test_name}_test.cpp Source/Core/audio_optional_codec_decoder.cpp)
  add_test(NAME ${test_name}_test COMMAND ${test_name}_test)
  mtb_keep_asserts(${test_name}_test)
 endforeach()
 foreach(test_name
   mtb_fsr_gpu_runtime_contract
   mtb_fsr_provider
   mtb_graphics_quality_session
   mtb_lsr_cpu_bridge
   mtb_hip_compute_provider
   mtb_hip_uma_budget
   mtb_mtbx_hip_frame_step
   mtb_mtbx_hip_physics)
  add_executable(${test_name}_test Tests/${test_name}_test.cpp)
  target_link_libraries(${test_name}_test PRIVATE mtb_accelerators Threads::Threads)
  # They write small models and files into a folder of their own.
  set(fixture_dir "${CMAKE_CURRENT_BINARY_DIR}/fixtures/${test_name}_test")
  file(MAKE_DIRECTORY "${fixture_dir}")
  add_test(NAME ${test_name}_test COMMAND ${test_name}_test "${fixture_dir}")
  mtb_keep_asserts(${test_name}_test)
 endforeach()
 # Windows only: adapter facts from a live D3D12 device (WARP on CI runners).
 if(WIN32)
  add_executable(dx12_adapter_facts_test Tests/dx12_adapter_facts_test.cpp)
  target_compile_definitions(dx12_adapter_facts_test PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(dx12_adapter_facts_test PRIVATE mtb_accelerators d3d12 dxgi)
  add_test(NAME dx12_adapter_facts_test COMMAND dx12_adapter_facts_test)
  mtb_keep_asserts(dx12_adapter_facts_test)
  # The FidelityFX SDK binding on WARP (with or without the SDK compiled in).
  add_executable(mtb_fidelityfx_upscaler_test Tests/mtb_fidelityfx_upscaler_test.cpp)
  target_compile_definitions(mtb_fidelityfx_upscaler_test PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(mtb_fidelityfx_upscaler_test PRIVATE mtb_accelerators d3d12 dxgi)
  if(MTB_FIDELITYFX_DLLS)
   add_custom_command(TARGET mtb_fidelityfx_upscaler_test POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${MTB_FIDELITYFX_DLLS} "$<TARGET_FILE_DIR:mtb_fidelityfx_upscaler_test>")
  endif()
  add_test(NAME mtb_fidelityfx_upscaler_test COMMAND mtb_fidelityfx_upscaler_test)
  mtb_keep_asserts(mtb_fidelityfx_upscaler_test)
 endif()
 foreach(suite_name
   mtb_onnx_artifact_verifier_tests
   mtb_onnx_cpu_npu_adapter_tests
   mtb_ryzen_ai_provider_preflight_tests)
  add_executable(${suite_name} Tests/${suite_name}.cpp)
  target_link_libraries(${suite_name} PRIVATE mtb_accelerators Threads::Threads)
  # They write small models and files into a folder of their own.
  set(fixture_dir "${CMAKE_CURRENT_BINARY_DIR}/fixtures/${suite_name}")
  file(MAKE_DIRECTORY "${fixture_dir}")
  add_test(NAME ${suite_name} COMMAND ${suite_name} "${fixture_dir}")
  mtb_keep_asserts(${suite_name})
 endforeach()
 # 77: the machine does not allow creating symbolic links.
 set_tests_properties(voice_persistent_asset_paths_test PROPERTIES SKIP_RETURN_CODE 77)
 # The four headers no program includes yet (owner decision pending) keep
 # compiling against today's Core: clone_project_analyzer, dx12_runtime,
 # windows_video_frame_extraction, libvlc_playback_provider.
 add_executable(unreferenced_headers_compile_test Tests/unreferenced_headers_compile_test.cpp)
 target_include_directories(unreferenced_headers_compile_test PRIVATE Source/Core)
 target_compile_features(unreferenced_headers_compile_test PRIVATE cxx_std_20)
 if(WIN32)
  target_compile_definitions(unreferenced_headers_compile_test PRIVATE NOMINMAX)
  target_link_libraries(unreferenced_headers_compile_test PRIVATE d3d12 dxgi ole32)
 endif()
 if(MTB_ENABLE_LIBVLC)
  target_compile_definitions(unreferenced_headers_compile_test PRIVATE MTB_ENABLE_LIBVLC)
  target_include_directories(unreferenced_headers_compile_test PRIVATE "${MTB_LIBVLC_INCLUDE_DIR}")
  target_link_libraries(unreferenced_headers_compile_test PRIVATE "${MTB_LIBVLC_LIBRARY}")
 endif()
 add_test(NAME unreferenced_headers_compile_test COMMAND unreferenced_headers_compile_test)
 mtb_keep_asserts(unreferenced_headers_compile_test)
endif()

# Everything CTest will run, found from the registrations themselves. Building
# this target means no registered test can be reported as "Not Run".
if(BUILD_TESTING)
 get_property(registered_tests DIRECTORY PROPERTY TESTS)
 set(registered_targets)
 foreach(registered_name IN LISTS registered_tests)
  if(TARGET ${registered_name})
   list(APPEND registered_targets ${registered_name})
  endif()
 endforeach()
 add_custom_target(mtb_all_tests DEPENDS ${registered_targets})
endif()

# Development-only source quality system (never shipped; see the file).
include(tools/source_quality/SourceQuality.cmake)
# Keep the Windows Release inventory complete when new test files arrive.
# Runs last, after every block above has registered its tests (the Blueprint
# suites are registered below the old position of this check).
if(WIN32 AND MSVC AND BUILD_TESTING AND MTB_FULL_TEST_SUITE)
 file(GLOB regression_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Tests/*_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/Tests/*_tests.cpp")
 foreach(source IN LISTS regression_sources)
  get_filename_component(test_target "${source}" NAME_WE)
  if(NOT TARGET ${test_target} OR NOT TEST ${test_target})
   message(FATAL_ERROR "Missing Windows regression registration for ${source}")
  endif()
  mtb_keep_asserts(${test_target})
 endforeach()
endif()
