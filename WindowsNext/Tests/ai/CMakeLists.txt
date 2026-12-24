cmake_minimum_required(VERSION 3.20)
project(mtb_npu_portability_test LANGUAGES CXX)

include(CTest)

add_executable(npu_detection_portability_test
  npu_detection_portability_test.cpp
)

target_compile_features(npu_detection_portability_test PRIVATE cxx_std_20)

if(MSVC)
  target_compile_options(npu_detection_portability_test PRIVATE /W4 /WX /permissive-)
else()
  target_compile_options(npu_detection_portability_test PRIVATE
    -Wall -Wextra -Wpedantic -Werror
  )
endif()

add_test(
  NAME npu_detection_portability_test
  COMMAND npu_detection_portability_test
)
