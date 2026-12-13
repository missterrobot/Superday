qt_add_executable(superday_tests
    test_main.cpp
)

target_link_libraries(superday_tests
    PRIVATE
        superday_core
        Qt6::Test
)

add_test(NAME superday_tests COMMAND superday_tests)
