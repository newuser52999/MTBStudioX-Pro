cmake_minimum_required(VERSION 3.20)
project(mtb_hi_identified_journal LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_library(mtb_hi_identified_journal
  src/identified_journal.cpp
  ../patch20/src/learning_journal.cpp
  ../patch22/src/canonical_record.cpp
  ../patch21/src/sha256.cpp)
target_include_directories(mtb_hi_identified_journal PUBLIC
  include
  ../patch20/include
  ../patch22/include
  ../patch21/include
  ../patch19/include)
if(MSVC)
  target_compile_options(mtb_hi_identified_journal PRIVATE /W4 /WX /permissive- /utf-8)
else()
  target_compile_options(mtb_hi_identified_journal PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Werror)
endif()
add_executable(identified_journal_tests tests/identified_journal_tests.cpp)
target_link_libraries(identified_journal_tests PRIVATE mtb_hi_identified_journal)
if(MSVC)
  target_compile_options(identified_journal_tests PRIVATE /W4 /WX /permissive- /utf-8)
else()
  target_compile_options(identified_journal_tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Werror)
endif()
enable_testing()
add_test(NAME identified_journal_tests COMMAND identified_journal_tests)
