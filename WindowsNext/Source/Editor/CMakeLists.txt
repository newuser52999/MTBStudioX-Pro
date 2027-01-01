# MTBStudioX Pro Editor: optional Qt 6 Widgets front end (owner-approved
# 2026-12-14). Included only with -DMTB_BUILD_QT_EDITOR=ON, so the native
# runtime and every existing target build exactly as before without Qt.
# Qt is linked dynamically (LGPL v3): the Qt DLLs ship beside the program and
# can be replaced by the user. Cinema uses Qt OpenGL for offscreen frames.
find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets OpenGL Network)

if(NOT TARGET mtbx_claude_router)
 add_subdirectory("../../../integrations/ClaudeRouter" claude_router EXCLUDE_FROM_ALL)
endif()

if(NOT TARGET mtb_character_generation)
 add_subdirectory("../../../packages/character_generation/patch38" character_runtime EXCLUDE_FROM_ALL)
endif()

add_executable(mtbstudiox_editor
 editor_main.cpp
 character_panel.cpp character_panel.hpp
 character_view.cpp character_mesh.cpp character_style.hpp
 cinema_scene.cpp cinema_scene.hpp cinema_glb.cpp cinema_outfit.hpp creator_test.cpp player_sprite.cpp player_sprite.hpp fight_view.cpp fight_view.hpp fight_standalone.cpp fight_movie.cpp fight_movie.hpp fight_arena.cpp fight_arena.hpp
 cinema_renderer.cpp cinema_renderer.hpp
 cinema_project.cpp cinema_project.hpp
 cinema_dialog.cpp cinema_dialog.hpp
 cinema_test.cpp
 movie_picture.cpp movie_picture.hpp
 main_window.cpp main_window.hpp
 claude_prompt.cpp claude_prompt.hpp claude_prompt_test.cpp
 project_wizard.cpp project_wizard.hpp
 editor_document.cpp editor_document.hpp
 workspaces.cpp workspaces.hpp
 editor_views.cpp editor_views.hpp
 glb_mesh.cpp glb_mesh.hpp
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
# Controllers for the fight view and --play-fight: the same opt-in SDL3
# provider as the Windows app (-DMTB_ENABLE_SDL3=ON), on every platform.
if(MTB_ENABLE_SDL3)
 find_package(SDL3 CONFIG REQUIRED)
 target_compile_definitions(mtbstudiox_editor PRIVATE MTB_ENABLE_SDL3)
 target_link_libraries(mtbstudiox_editor PRIVATE SDL3::SDL3)
endif()
include(${CMAKE_CURRENT_LIST_DIR}/../../cmake/MtbNoFpContract.cmake) # fighting replay hashes: no FMA contraction
if(MTB_NO_FP_CONTRACT)
 target_compile_options(mtbstudiox_editor PRIVATE ${MTB_NO_FP_CONTRACT})
endif()
set_target_properties(mtbstudiox_editor PROPERTIES
 OUTPUT_NAME "MTBStudioX Editor"
 AUTOMOC ON AUTORCC ON
 WIN32_EXECUTABLE ON)
target_link_libraries(mtbstudiox_editor PRIVATE Qt6::Widgets Qt6::OpenGL Qt6::Network mtb_character_generation mtbx_claude_router)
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

if(WIN32)
 add_custom_target(mtbstudiox_editor_media
  COMMAND "${CMAKE_COMMAND}" -E copy_directory
          "$<TARGET_FILE_DIR:mtbstudiox_pro>/media" "$<TARGET_FILE_DIR:mtbstudiox_editor>/media"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different
          "${CMAKE_CURRENT_SOURCE_DIR}/Test Cinema GPU.cmd" "$<TARGET_FILE_DIR:mtbstudiox_editor>/"
  VERBATIM)
 add_dependencies(mtbstudiox_editor_media mtbstudiox_media)
 add_dependencies(mtbstudiox_editor mtbstudiox_editor_media)
 install(DIRECTORY "$<TARGET_FILE_DIR:mtbstudiox_editor>/media" DESTINATION .)
 install(FILES "Test Cinema GPU.cmd" DESTINATION .)
endif()
