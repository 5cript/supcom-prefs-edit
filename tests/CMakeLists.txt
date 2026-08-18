include(GoogleTest)

add_executable(spe-tests commit_tests.cpp)
set_common_options(spe-tests)
target_link_libraries(spe-tests PRIVATE spe-backend GTest::gtest_main)
set_target_properties(spe-tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

gtest_discover_tests(spe-tests)
