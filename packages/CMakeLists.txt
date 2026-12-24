cmake_minimum_required(VERSION 3.20)
project(mtb_pro_modules LANGUAGES CXX)
enable_testing()
# Creature rigs include humanoids and terrain. Stage production reuses terrain.
add_subdirectory(character_generation/patch39)
add_subdirectory(creative_production/patch37)
# Review pulls in evidence retrieval and the learning repository. Patch 29
# replaces the older telemetry target with the same name in patch 18.
foreach(version IN ITEMS 06 07 08 09 10 11 16 17 29 30 31 32)
  add_subdirectory(hybrid_intelligence/patch${version})
endforeach()

# Build the project-session adapter with the same rig and terrain libraries.
add_library(mtb_grounded_character INTERFACE)
target_compile_features(mtb_grounded_character INTERFACE cxx_std_20)
target_include_directories(mtb_grounded_character INTERFACE ../WindowsNext/Source/Core)
target_link_libraries(mtb_grounded_character INTERFACE mtb_character_generation)
set(preview_source "${CMAKE_CURRENT_SOURCE_DIR}/../WindowsNext/Source/Core/grounded_preview.cpp")
add_executable(grounded_character_test tests/grounded_character_test.cpp ${preview_source})
target_link_libraries(grounded_character_test PRIVATE mtb_grounded_character mtb_creative_production)
add_test(NAME grounded_character_test COMMAND grounded_character_test)

option(MTB_INCLUDE_WINDOWS_PRO "Also build the WindowsNext application and regression tests" OFF)
if(MTB_INCLUDE_WINDOWS_PRO)
  if(NOT WIN32)
    message(FATAL_ERROR "MTB_INCLUDE_WINDOWS_PRO requires a Windows toolchain")
  endif()
  add_subdirectory(../WindowsNext WindowsNext)
  target_compile_definitions(mtbstudiox_pro PRIVATE MTB_GROUNDED_PREVIEW)
  # Compile the generator with the application's own MSVC runtime selection.
  target_sources(mtbstudiox_pro PRIVATE ${preview_source}
    "${CMAKE_CURRENT_SOURCE_DIR}/procedural_generation/patch35/src/generation.cpp")
  target_include_directories(mtbstudiox_pro PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/character_generation/patch38/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/procedural_generation/patch35/include")
  if(MINGW)
    target_link_options(mtbstudiox_pro PRIVATE -municode)
    target_sources(mtbstudiox_pro PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/mingw_windows_guids.cpp")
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
endif()
