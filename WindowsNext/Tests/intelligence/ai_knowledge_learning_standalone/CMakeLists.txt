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

foreach(name IN ITEMS ai_research_algorithm_evaluation ai_research_failure_learning
    ai_research_knowledge_extractor ai_research_learning_bridge ai_research_quarantine
    ai_algorithm_improvement_planner ai_isolated_experiment_runner)
  add_executable(${name}_test ../${name}_test.cpp)
  target_compile_features(${name}_test PRIVATE cxx_std_20)
  target_link_libraries(${name}_test PRIVATE Threads::Threads)
  add_test(NAME ${name}_test COMMAND ${name}_test)
endforeach()

foreach(name IN ITEMS mtb_ai_creative_experiment_ledger sim_make_ai_policy)
  add_executable(${name}_test ../../${name}_test.cpp)
  target_compile_features(${name}_test PRIVATE cxx_std_17)
  target_link_libraries(${name}_test PRIVATE Threads::Threads)
  add_test(NAME ${name}_test COMMAND ${name}_test)
endforeach()

add_executable(ai_local_learning_test ../ai_local_learning_test.cpp)
target_compile_features(ai_local_learning_test PRIVATE cxx_std_17)
target_link_libraries(ai_local_learning_test PRIVATE Threads::Threads)
set(learning_path "${CMAKE_CURRENT_BINARY_DIR}/restart-fixture.mtblearn")
add_test(NAME learning_write COMMAND ai_local_learning_test write "${learning_path}")
add_test(NAME learning_read COMMAND ai_local_learning_test read "${learning_path}")
add_test(NAME learning_recover COMMAND ai_local_learning_test recover "${learning_path}")
set_tests_properties(learning_write PROPERTIES FIXTURES_SETUP stored_learning)
set_tests_properties(learning_read learning_recover PROPERTIES FIXTURES_REQUIRED stored_learning)
set_tests_properties(learning_recover PROPERTIES DEPENDS learning_read)

add_executable(ai_startup_test ../ai_startup_test.cpp)
target_compile_features(ai_startup_test PRIVATE cxx_std_17)
target_link_libraries(ai_startup_test PRIVATE Threads::Threads)
add_test(NAME ai_startup_test COMMAND ai_startup_test)
