cmake_minimum_required(VERSION 3.20)
project(mtb_hi_learning_workbench LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Bring in the already-reviewed bounded TXT preview -> explicit approval ->
# persistent snapshot pipeline. This also supplies Patch 32/32B/32C targets.
add_subdirectory(../patch32d patch32d)

# Patch 32E was developed on a parallel branch. Compile its implementation
# against the snapshot target already created above, avoiding duplicate CMake
# target names or duplicate copies of Patch 32B.
add_library(mtb_hi_knowledge_quality_integrated
  ../patch32e/src/knowledge_quality.cpp
)
target_include_directories(mtb_hi_knowledge_quality_integrated PUBLIC
  include
  ../patch32e/include
  ../patch32b/include
  ../patch32/include
)
target_link_libraries(mtb_hi_knowledge_quality_integrated PUBLIC
  mtb_hi_knowledge_snapshot
)
if(MSVC)
  target_compile_options(mtb_hi_knowledge_quality_integrated PRIVATE /W4 /WX /permissive- /utf-8)
else()
  target_compile_options(mtb_hi_knowledge_quality_integrated PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Werror
  )
endif()

add_executable(mtb_hi_learn src/mtb_hi_learn.cpp)
target_link_libraries(mtb_hi_learn PRIVATE
  mtb_hi_txt_import
  mtb_hi_knowledge_quality_integrated
)
if(MSVC)
  target_compile_options(mtb_hi_learn PRIVATE /W4 /WX /permissive- /utf-8)
else()
  target_compile_options(mtb_hi_learn PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Werror
  )
endif()

add_executable(mtb_hi_learning_workbench_tests tests/learning_workbench_tests.cpp)
target_link_libraries(mtb_hi_learning_workbench_tests PRIVATE
  mtb_hi_txt_import
  mtb_hi_knowledge_quality_integrated
)
if(MSVC)
  target_compile_options(mtb_hi_learning_workbench_tests PRIVATE /W4 /WX /permissive- /utf-8)
else()
  target_compile_options(mtb_hi_learning_workbench_tests PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Werror
  )
endif()

enable_testing()
add_test(NAME mtb_hi_learning_workbench_tests COMMAND mtb_hi_learning_workbench_tests)
