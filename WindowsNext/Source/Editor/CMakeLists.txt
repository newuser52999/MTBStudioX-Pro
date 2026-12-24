# MTBStudioX Pro Editor: optional Qt 6 Widgets front end (owner-approved
# 2026-12-14). Included only with -DMTB_BUILD_QT_EDITOR=ON, so the native
# runtime and every existing target build exactly as before without Qt.
# Qt is linked dynamically (LGPL v3): the Qt DLLs ship beside the program and
# can be replaced by the user. ShaderTools bakes the shaders at build time.

# Keep package test projects out of the editor's own test profiles.
function(mtb_link_character_runtime)
 set(BUILD_TESTING OFF)
 add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../../../packages/character_generation/patch38"
                  "${CMAKE_CURRENT_BINARY_DIR}/character_runtime" EXCLUDE_FROM_ALL)
endfunction()
if(NOT TARGET mtb_character_generation)
 mtb_link_character_runtime()
endif()

add_library(mtb_character_preview STATIC
 character_gpu.cpp character_gpu.hpp
 character_compute.cpp character_compute.hpp
 secondary_motion.cpp secondary_motion.hpp
 glb_mesh.cpp glb_mesh.hpp glb_playback.cpp glb_surface.cpp glb_surface.hpp live_mesh.cpp live_mesh.hpp
 character_session.cpp character_session.hpp
 character_runtime.cpp character_runtime.hpp character_canvas.cpp)
target_link_libraries(mtb_character_preview PUBLIC Qt6::Widgets mtb_character_generation)
target_link_libraries(mtb_character_preview PRIVATE Qt6::GuiPrivate)
qt_add_shaders(mtb_character_preview mtb_character_shaders
 PREFIX "/" DEPENDS shaders/material.glsl GLSL "330" HLSL 50 NOMSL
 FILES shaders/character.vert shaders/character.frag shaders/shadow.frag)
qt_add_shaders(mtb_character_preview mtb_compute_shaders
 PREFIX "/" GLSL "430" HLSL 50 NOMSL
 FILES shaders/skin.comp shaders/normals.comp)
target_compile_definitions(mtb_character_preview PUBLIC QT_NO_KEYWORDS)
mtb_character_warnings(mtb_character_preview)

add_executable(mtbstudiox_editor
 editor_main.cpp
 main_window.cpp main_window.hpp
 project_wizard.cpp project_wizard.hpp
 editor_document.cpp editor_document.hpp
 workspaces.cpp workspaces.hpp
 editor_views.cpp editor_views.hpp
 shell_widgets.cpp shell_widgets.hpp
 zip_writer.cpp zip_writer.hpp
 timeline_player.cpp timeline_player.hpp
 rig.cpp rig.hpp
 system_panel.cpp system_panel.hpp
 play_test.cpp play_test.hpp
 blueprint_studio.cpp blueprint_studio.hpp
 ../Core/audio_optional_codec_decoder.cpp
 prompt_interpreter.hpp build_stamp.hpp
 resources/editor.qrc)
set_target_properties(mtbstudiox_editor PROPERTIES
 OUTPUT_NAME "MTBStudioX Editor"
 AUTOMOC ON AUTORCC ON
 WIN32_EXECUTABLE ON)
target_link_libraries(mtbstudiox_editor PRIVATE mtb_character_preview)
# Core uses names such as "slots"; keep Qt's keyword macros out of the way.
target_compile_definitions(mtbstudiox_editor PRIVATE QT_NO_KEYWORDS)

if(NOT DEFINED MTB_BUILD_VERSION)
 set(MTB_BUILD_VERSION "0.0.0.0")
endif()
if(NOT DEFINED MTB_BUILD_COMMIT)
 set(MTB_BUILD_COMMIT "development")
endif()
target_compile_definitions(mtbstudiox_editor PRIVATE
 "MTBX_EDITOR_VERSION=\"${MTB_BUILD_VERSION}\"" "MTBX_EDITOR_COMMIT=\"${MTB_BUILD_COMMIT}\""
)

if(WIN32)
 target_compile_definitions(mtbstudiox_editor PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
 # Core helpers the editor calls: DX12 viewport bridge, SAPI voices, PlaySound.
 target_link_libraries(mtbstudiox_editor PRIVATE d3d12 dxgi d3dcompiler ole32 sapi winmm windowscodecs)
endif()
if(MSVC)
 target_compile_options(mtbstudiox_editor PRIVATE /W3 /utf-8 /permissive-)
 target_link_options(mtbstudiox_editor PRIVATE /DEBUG)
 # Clone Mode's "Find scenes" reads video with Media Foundation. Delay-load it
 # so the editor still starts on Windows N editions without the Media Feature
 # Pack; media_foundation_available() guards the call.
 target_link_options(mtbstudiox_editor PRIVATE /DELAYLOAD:mfplat.dll /DELAYLOAD:mfreadwrite.dll)
 target_link_libraries(mtbstudiox_editor PRIVATE delayimp)
 # Qt's DLLs use the DLL C++ runtime, so the editor does too (unlike the
 # statically linked native runtime). windeployqt ships the redistributable.
 set_property(TARGET mtbstudiox_editor PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
else()
 target_compile_options(mtbstudiox_editor PRIVATE -Wall -Wno-misleading-indentation)
endif()

install(TARGETS mtbstudiox_editor RUNTIME DESTINATION .)

add_executable(character_benchmark character_benchmark.cpp)
target_link_libraries(character_benchmark PRIVATE mtb_character_preview)
target_compile_definitions(character_benchmark PRIVATE "MTB_BENCHMARK_COMMIT=\"${MTB_BUILD_COMMIT}\"")
qt_add_resources(character_benchmark benchmark_sample PREFIX "/benchmark"
 BASE resources FILES resources/Trail.glb)
mtb_character_warnings(character_benchmark)
install(TARGETS character_benchmark RUNTIME DESTINATION .)
