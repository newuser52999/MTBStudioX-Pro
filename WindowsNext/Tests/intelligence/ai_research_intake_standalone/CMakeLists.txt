cmake_minimum_required(VERSION 3.20)
project(mtb_ai_research_intake_test LANGUAGES CXX)

include(CTest)

add_executable(ai_research_intake_test
  ../ai_research_intake_test.cpp
)
target_compile_features(ai_research_intake_test PRIVATE cxx_std_20)

if(MSVC)
  target_compile_options(ai_research_intake_test PRIVATE /W4 /WX /permissive-)
else()
  target_compile_options(ai_research_intake_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

add_test(NAME ai_research_intake_test COMMAND ai_research_intake_test)
