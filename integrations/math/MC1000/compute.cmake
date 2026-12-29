option(MTB_ENABLE_CXX26 "Use C++26 for native and HM targets when available" ON)

# Check the effective dialect. Some toolchains accept a flag but only
# provide C++23. Keep the original target standards on older hosts.
function(mtb_check_cxx26)
  set(MTB_HAS_CXX26 OFF PARENT_SCOPE)
  set(MTB_MSVC_LATEST OFF PARENT_SCOPE)
  if(NOT MTB_ENABLE_CXX26)
    return()
  endif()
  include(CheckCXXSourceCompiles)
  set(probe "
    #include <string>
    #if defined(_MSVC_LANG)
    static_assert(_MSVC_LANG > 202302L);
    #else
    static_assert(__cplusplus > 202302L);
    #endif
    int main() { return std::string{}.size() != 0; }
  ")
  if("cxx_std_26" IN_LIST CMAKE_CXX_COMPILE_FEATURES)
    set(CMAKE_CXX_STANDARD 26)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
    check_cxx_source_compiles("${probe}" MTB_CXX26_PROBE)
    if(MTB_CXX26_PROBE)
      set(MTB_HAS_CXX26 ON PARENT_SCOPE)
      return()
    endif()
  endif()

  # MSVC can expose the preview before CMake knows about cxx_std_26.
  # Avoid a second inherited /std:c++20 switch overriding the probe.
  if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    unset(CMAKE_CXX_STANDARD)
    set(CMAKE_REQUIRED_FLAGS "${CMAKE_REQUIRED_FLAGS} /std:c++latest")
    check_cxx_source_compiles("${probe}" MTB_MSVC_LATEST_PROBE)
    if(MTB_MSVC_LATEST_PROBE)
      set(MTB_HAS_CXX26 ON PARENT_SCOPE)
      set(MTB_MSVC_LATEST ON PARENT_SCOPE)
    else()
      message(STATUS "MSVC preview check failed, retaining baseline standards")
    endif()
  endif()
endfunction()
mtb_check_cxx26()

function(mtb_math_dialect target)
  if(MTB_MSVC_LATEST)
    set_property(TARGET ${target} PROPERTY CXX_STANDARD)
    set_property(TARGET ${target} PROPERTY CXX_STANDARD_REQUIRED OFF)
    target_compile_definitions(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:MTB_MSVC_CXX26_PREVIEW>")
    target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/std:c++latest>")
    message(STATUS "${target} uses MSVC C++26 preview mode")
  elseif(MTB_HAS_CXX26)
    set_target_properties(${target} PROPERTIES CXX_STANDARD 26 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
    message(STATUS "${target} uses C++26 mode")
  else()
    target_compile_features(${target} PRIVATE cxx_std_17)
  endif()
endfunction()

function(mtb_add_hm_math)
  add_executable(mtb_hm_math "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/hm_math.cpp")
  mtb_math_dialect(mtb_hm_math)
  add_test(NAME mc1000_hm_batch_test COMMAND "${CMAKE_COMMAND}"
    "-DHM_EXE=$<TARGET_FILE:mtb_hm_math>"
    -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/hm_batch_test.cmake")
endfunction()

function(mtb_add_compute target)
  target_sources(${target} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/amd_compute.cpp")
  target_include_directories(${target} SYSTEM PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../opencl/include")
  target_link_libraries(${target} PRIVATE ${CMAKE_DL_LIBS})
  mtb_math_dialect(${target})
  if(MSVC)
    target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/utf-8>")
  endif()
endfunction()

function(mtb_add_compute_test)
  mtb_add_hm_math()
  add_executable(mtb_amd_check "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/amd_check.cpp")
  mtb_add_compute(mtb_amd_check)
  target_compile_definitions(mtb_amd_check PRIVATE MTB_OPENCL_TESTING)
  add_test(NAME mc1000_compute_test COMMAND mtb_amd_check)
endfunction()
