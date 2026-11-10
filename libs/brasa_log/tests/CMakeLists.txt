brasa_make_external(googletest)
include(GoogleTest)

add_executable(brasa_log_tests log_correct_messages.cpp)
target_link_libraries(brasa_log_tests PRIVATE brasa::log GTest::gtest_main)
set_target_properties(brasa_log_tests PROPERTIES CXX_EXTENSIONS OFF)

gtest_discover_tests(brasa_log_tests TEST_PREFIX "brasa.log." DISCOVERY_MODE PRE_TEST PROPERTIES ENVIRONMENT "TZ=UTC+3")
