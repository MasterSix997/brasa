# Pin the test time zone so expected local timestamps do not depend on the machine running CTest.
brasa_add_tests(log ENVIRONMENT "TZ=UTC+3" SOURCES log_correct_messages.cpp)
