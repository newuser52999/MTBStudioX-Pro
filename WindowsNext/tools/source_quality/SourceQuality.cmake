# Copyright (c) 2026 MTBSTUDIOX. All rights reserved.
# MTBStudioX Pro Source Quality System - Claude's verified version (2026-12-18).
#
# Development tools only. Included from WindowsNext/CMakeLists.txt after every
# shipping target exists. Nothing here is linked into the app, the editor or
# an exported game; the guard at the bottom fails the configure step if that
# ever changes, and a test checks the built app for the tool's marker string.

option(MTB_BUILD_SOURCE_QUALITY "Build the development-only source quality tools and tests" ${BUILD_TESTING})

set(MTB_SOURCE_QUALITY_DIR "${CMAKE_CURRENT_LIST_DIR}")

if(MTB_BUILD_SOURCE_QUALITY)
 find_package(Threads REQUIRED)
 add_library(mtb_source_quality INTERFACE)
 target_include_directories(mtb_source_quality INTERFACE "${MTB_SOURCE_QUALITY_DIR}/include")
 target_compile_features(mtb_source_quality INTERFACE cxx_std_20)
 target_link_libraries(mtb_source_quality INTERFACE Threads::Threads)
 if(MSVC)
  target_compile_options(mtb_source_quality INTERFACE /utf-8)
 endif()

 add_executable(mtb_source_audit "${MTB_SOURCE_QUALITY_DIR}/mtb_source_audit.cpp")
 target_link_libraries(mtb_source_audit PRIVATE mtb_source_quality)

 if(BUILD_TESTING)
  add_executable(mtb_source_quality_test "${MTB_SOURCE_QUALITY_DIR}/tests/mtb_source_quality_test.cpp")
  target_link_libraries(mtb_source_quality_test PRIVATE mtb_source_quality)
  foreach(section foundation duplicates source includes graph dead_code symbols assets build dashboard)
   add_test(NAME mtb_source_quality_${section} COMMAND mtb_source_quality_test ${section})
  endforeach()

  # Audit the real engine tree on every test run. Read only; exits 0 unless
  # the tool itself fails. The report lands in the build folder.
  add_test(NAME mtb_source_quality_engine_audit
   COMMAND mtb_source_audit
    --root "${CMAKE_CURRENT_SOURCE_DIR}"
    --out "${CMAKE_BINARY_DIR}/source-quality-report"
    --reference "${CMAKE_CURRENT_SOURCE_DIR}/CMakeLists.txt"
    --reference "${CMAKE_CURRENT_SOURCE_DIR}/Source/Editor/CMakeLists.txt"
    --reference "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks/run_benchmarks.sh"
    --build-dir "${CMAKE_BINARY_DIR}"
    --budget-seconds 300)

  if(TARGET mtb_all_tests)
   add_dependencies(mtb_all_tests mtb_source_quality_test mtb_source_audit)
  endif()
 endif()
endif()

# Runtime isolation: shipping targets must not compile, include or link any
# part of the quality system.
foreach(shipping mtbstudiox_pro mtbstudiox_editor)
 if(TARGET ${shipping})
  foreach(property SOURCES INCLUDE_DIRECTORIES LINK_LIBRARIES INTERFACE_LINK_LIBRARIES)
   get_target_property(value ${shipping} ${property})
   if(value AND "${value}" MATCHES "source_quality|mtb_audit")
    message(FATAL_ERROR "${shipping} ${property} reaches the development-only source quality tools: ${value}")
   endif()
  endforeach()
  if(BUILD_TESTING)
   # Plain paths, not $<TARGET_FILE:...>: CTest would treat that as a build
   # dependency and refuse to start the test in builds that only make the tests.
   get_target_property(shipping_name ${shipping} OUTPUT_NAME)
   if(NOT shipping_name)
    set(shipping_name ${shipping})
   endif()
   get_target_property(shipping_dir ${shipping} BINARY_DIR)
   add_test(NAME mtb_source_quality_runtime_isolation_${shipping}
    COMMAND "${CMAKE_COMMAND}" "-DSEARCH_DIR=${shipping_dir}" "-DCONFIG=$<CONFIG>"
     "-DNAME=${shipping_name}${CMAKE_EXECUTABLE_SUFFIX}"
     -P "${MTB_SOURCE_QUALITY_DIR}/check_runtime_isolation.cmake")
   set_tests_properties(mtb_source_quality_runtime_isolation_${shipping} PROPERTIES SKIP_REGULAR_EXPRESSION "Binary not built")
  endif()
 endif()
endforeach()
