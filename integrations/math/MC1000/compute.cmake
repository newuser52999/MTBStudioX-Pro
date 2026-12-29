option(MTB_ENABLE_CXX26 "Use C++26 for native and HM targets when available" ON)

# Check the effective dialect. Some toolchains accept a flag but only
# provide C++23. Keep the original target standards on older hosts.
function(mtb_check_cxx26)
  set(MTB_HAS_CXX26 OFF PARENT_SCOPE)
  if(MTB_ENABLE_CXX26 AND "cxx_std_26" IN_LIST CMAKE_CXX_COMPILE_FEATURES)
    include(CheckCXXSourceCompiles)
    set(CMAKE_CXX_STANDARD 26)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
    check_cxx_source_compiles("
      #include <string>
      #if defined(_MSVC_LANG)
      static_assert(_MSVC_LANG > 202302L);
      #else
      static_assert(__cplusplus > 202302L);
      #endif
      int main() { return std::string{}.size() != 0; }
    " MTB_CXX26_PROBE)
    set(MTB_HAS_CXX26 ${MTB_CXX26_PROBE} PARENT_SCOPE)
  endif()
endfunction()
mtb_check_cxx26()

function(mtb_math_dialect target)
  target_compile_features(${target} PRIVATE cxx_std_17)
  if(MTB_HAS_CXX26)
    set_target_properties(${target} PROPERTIES CXX_STANDARD 26 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
    message(STATUS "${target} uses C++26 mode")
  endif()
endfunction()

function(mtb_add_hm_math)
  add_executable(mtb_hm_math "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/hm_math.cpp")
  mtb_math_dialect(mtb_hm_math)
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
  add_executable(mtb_amd_check "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/amd_check.cpp")
  mtb_add_compute(mtb_amd_check)
  target_compile_definitions(mtb_amd_check PRIVATE MTB_OPENCL_TESTING)
  add_test(NAME mc1000_compute_test COMMAND mtb_amd_check)
endfunction()
