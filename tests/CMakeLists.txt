qt_add_executable(interviewcopilot_tests
    test_main.cpp
)

target_link_libraries(interviewcopilot_tests
    PRIVATE
        interviewcopilot_core
        Qt6::Test
)

add_test(NAME interviewcopilot_tests COMMAND interviewcopilot_tests)
