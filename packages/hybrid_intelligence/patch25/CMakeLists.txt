cmake_minimum_required(VERSION 3.20)
project(mtb_hi_bm25_learning_index LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_library(mtb_hi_bm25_learning_index src/bm25_learning_index.cpp)
target_include_directories(mtb_hi_bm25_learning_index PUBLIC
  include
  ../patch23/include
  ../patch20/include
  ../patch22/include
  ../patch21/include
  ../patch19/include)
if(MSVC)
  target_compile_options(mtb_hi_bm25_learning_index PRIVATE /W4 /WX /permissive- /utf-8)
else()
  target_compile_options(mtb_hi_bm25_learning_index PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Werror)
endif()
add_executable(bm25_learning_index_tests tests/bm25_learning_index_tests.cpp)
target_link_libraries(bm25_learning_index_tests PRIVATE mtb_hi_bm25_learning_index)
if(MSVC)
  target_compile_options(bm25_learning_index_tests PRIVATE /W4 /WX /permissive- /utf-8)
else()
  target_compile_options(bm25_learning_index_tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Werror)
endif()
enable_testing()
add_test(NAME bm25_learning_index_tests COMMAND bm25_learning_index_tests)
