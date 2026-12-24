cmake_minimum_required(VERSION 3.20)
project(mtb_ai_knowledge_learning_test LANGUAGES CXX)

include(CTest)
find_package(Threads REQUIRED)

add_executable(ai_knowledge_learning_test
  ../ai_knowledge_learning_test.cpp
)
target_compile_features(ai_knowledge_learning_test PRIVATE cxx_std_20)
target_link_libraries(ai_knowledge_learning_test PRIVATE Threads::Threads)

if(MSVC)
  target_compile_options(ai_knowledge_learning_test PRIVATE /W4 /WX /permissive-)
else()
  target_compile_options(ai_knowledge_learning_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

add_test(NAME ai_knowledge_learning_test COMMAND ai_knowledge_learning_test)
