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

add_executable(override_command_parser_test
  ../override_command_parser_test.cpp
)
target_compile_features(override_command_parser_test PRIVATE cxx_std_20)

if(MSVC)
  target_compile_options(override_command_parser_test PRIVATE /W4 /WX /permissive-)
else()
  target_compile_options(override_command_parser_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

add_test(NAME override_command_parser_test COMMAND override_command_parser_test)

add_executable(override_task_bridge_test
  ../override_task_bridge_test.cpp
)
target_compile_features(override_task_bridge_test PRIVATE cxx_std_20)

if(MSVC)
  target_compile_options(override_task_bridge_test PRIVATE /W4 /WX /permissive-)
else()
  target_compile_options(override_task_bridge_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

add_test(NAME override_task_bridge_test COMMAND override_task_bridge_test)
