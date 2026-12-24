cmake_minimum_required(VERSION 3.20)
project(mtb_hi_contextual_learning_search LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_library(mtb_hi_contextual_learning_search
  src/contextual_learning_search.cpp
  ../patch25/src/bm25_learning_index.cpp)
target_include_directories(mtb_hi_contextual_learning_search PUBLIC
  include
  ../patch25/include
  ../patch23/include
  ../patch20/include
  ../patch22/include
  ../patch21/include
  ../patch19/include)
if(MSVC)
  target_compile_options(mtb_hi_contextual_learning_search PRIVATE /W4 /WX /permissive- /utf-8)
else()
  target_compile_options(mtb_hi_contextual_learning_search PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Werror)
endif()
add_executable(contextual_learning_search_tests tests/contextual_learning_search_tests.cpp)
target_link_libraries(contextual_learning_search_tests PRIVATE mtb_hi_contextual_learning_search)
if(MSVC)
  target_compile_options(contextual_learning_search_tests PRIVATE /W4 /WX /permissive- /utf-8)
else()
  target_compile_options(contextual_learning_search_tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Werror)
endif()
enable_testing()
add_test(NAME contextual_learning_search_tests COMMAND contextual_learning_search_tests)
