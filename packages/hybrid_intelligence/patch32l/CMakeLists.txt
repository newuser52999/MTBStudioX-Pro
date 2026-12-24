cmake_minimum_required(VERSION 3.20)
project(mtb_hi_development_coordinator_service LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_library(mtb_hi_development_coordinator_service
 src/development_coordinator_service.cpp
 ../patch32k/src/experiment_coordinator_bridge.cpp
 ../patch32j/src/development_coordinator_store.cpp
 ../patch32i/src/development_coordinator.cpp
 ../patch32f/src/experiment_governance.cpp)
target_include_directories(mtb_hi_development_coordinator_service PUBLIC
 include ../patch32k/include ../patch32j/include ../patch32i/include ../patch32f/include)
if(MSVC)
 target_compile_options(mtb_hi_development_coordinator_service PRIVATE /W4 /WX /permissive- /utf-8)
else()
 target_compile_options(mtb_hi_development_coordinator_service PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Werror)
endif()
add_executable(development_coordinator_service_tests tests/development_coordinator_service_tests.cpp)
target_link_libraries(development_coordinator_service_tests PRIVATE mtb_hi_development_coordinator_service)
if(MSVC)
 target_compile_options(development_coordinator_service_tests PRIVATE /W4 /WX /permissive- /utf-8)
else()
 target_compile_options(development_coordinator_service_tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Werror)
endif()
enable_testing()
add_test(NAME development_coordinator_service_tests COMMAND development_coordinator_service_tests)
