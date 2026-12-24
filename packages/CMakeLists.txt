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
endif()
