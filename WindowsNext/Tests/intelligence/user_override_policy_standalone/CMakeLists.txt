cmake_minimum_required(VERSION 3.20)
project(mtb_user_override_policy_test LANGUAGES CXX)

include(CTest)

add_executable(user_override_policy_test
  ../user_override_policy_test.cpp
)
target_compile_features(user_override_policy_test PRIVATE cxx_std_20)

if(MSVC)
  target_compile_options(user_override_policy_test PRIVATE /W4 /WX /permissive-)
else()
  target_compile_options(user_override_policy_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

add_test(NAME user_override_policy_test COMMAND user_override_policy_test)
