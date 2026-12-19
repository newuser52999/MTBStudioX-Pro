cmake_minimum_required(VERSION 3.16)
project(MTBForMeshProvider LANGUAGES CXX)

add_library(mtb_formesh INTERFACE)
target_include_directories(mtb_formesh INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(mtb_formesh INTERFACE cxx_std_17)

# The provider and discovery policy are dependency-free. The concrete HTTP
# adapter is optional so machines without libcurl development files can still
# configure, build and test the core provider.
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
  pkg_check_modules(MTB_LIBCURL QUIET IMPORTED_TARGET libcurl)
endif()

if(TARGET PkgConfig::MTB_LIBCURL)
  set(MTB_FORMESH_CURL_TARGET PkgConfig::MTB_LIBCURL)
else()
  find_package(CURL QUIET)
  if(CURL_FOUND AND TARGET CURL::libcurl)
    set(MTB_FORMESH_CURL_TARGET CURL::libcurl)
  endif()
endif()

if(MTB_FORMESH_CURL_TARGET)
  add_library(mtb_formesh_http INTERFACE)
  target_link_libraries(mtb_formesh_http
    INTERFACE mtb_formesh ${MTB_FORMESH_CURL_TARGET})
  set(MTB_FORMESH_HTTP_AVAILABLE TRUE)
else()
  set(MTB_FORMESH_HTTP_AVAILABLE FALSE)
  message(STATUS
    "libcurl development files not found: ForMesh3D HTTP adapter/test disabled; core provider tests remain available")
endif()

include(CTest)
if(BUILD_TESTING)
  add_executable(mtb_formesh_provider_test test.cpp)
  target_link_libraries(mtb_formesh_provider_test PRIVATE mtb_formesh)
  add_test(NAME mtb_formesh_provider_test COMMAND mtb_formesh_provider_test)

  add_executable(mtb_formesh_discovery_test discovery_test.cpp)
  target_link_libraries(mtb_formesh_discovery_test PRIVATE mtb_formesh)
  add_test(NAME mtb_formesh_discovery_test COMMAND mtb_formesh_discovery_test)

  if(MTB_FORMESH_HTTP_AVAILABLE)
    add_executable(mtb_formesh_http_test http_test.cpp)
    target_link_libraries(mtb_formesh_http_test PRIVATE mtb_formesh_http)
    add_test(NAME mtb_formesh_http_test COMMAND mtb_formesh_http_test)
  endif()
endif()
