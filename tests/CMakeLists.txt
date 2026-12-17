qt_add_executable(superday_tests
    test_main.cpp
    ../src/transcription/TranscriptWriter.cpp
    ../src/audio/WhisperEngine.cpp
    ../src/platform/common/PlatformInfo.cpp
)

target_link_libraries(superday_tests
    PRIVATE
        superday_core
        Qt6::Test
        Qt6::Gui
)
if(WIN32)
    target_link_libraries(superday_tests PRIVATE advapi32 shell32 user32)
endif()

if(WIN32)
    target_link_libraries(superday_tests PRIVATE shell32 user32)
endif()

add_test(NAME superday_tests COMMAND superday_tests)
