cmake_minimum_required(VERSION 3.20)
project(mtb_character_generation LANGUAGES CXX)
set(CMAKE_CXX_EXTENSIONS OFF)
include(CTest)
if(NOT TARGET mtb_procedural_generation)
 add_subdirectory(../../procedural_generation/patch35 procedural_generation_patch35)
endif()

function(mtb_character_warnings target)
 if(MSVC)
  target_compile_options(${target} PRIVATE /W4 /WX /permissive- /utf-8)
 else()
  target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Werror)
 endif()
endfunction()

add_library(mtb_character_generation
 src/character_mesh.cpp
 src/character_deformation.cpp
 src/character_animation_qa.cpp
 src/character_animation_repair.cpp
 src/skeleton_pose.cpp
 src/two_bone_ik.cpp
 src/rig_chain_ik.cpp
 src/terrain_leg_ik.cpp
 src/locomotion.cpp
 src/jump.cpp
 src/motion_matching.cpp
 src/locomotion_motion.cpp
)
target_compile_features(mtb_character_generation PUBLIC cxx_std_20)
target_include_directories(mtb_character_generation PUBLIC include)
target_link_libraries(mtb_character_generation PUBLIC mtb_procedural_generation)
mtb_character_warnings(mtb_character_generation)

if(BUILD_TESTING)
 foreach(name IN ITEMS character_mesh character_mesh_repair character_deformation
                       character_animation_qa character_animation_repair
                       skeleton_pose two_bone_ik rig_chain_ik terrain_leg_ik locomotion locomotion_transition jump motion_matching locomotion_motion)
  add_executable(${name}_tests tests/${name}_tests.cpp)
  target_link_libraries(${name}_tests PRIVATE mtb_character_generation)
  mtb_character_warnings(${name}_tests)
  add_test(NAME ${name}_tests COMMAND ${name}_tests)
 endforeach()
endif()
