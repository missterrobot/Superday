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
    add_dependencies(superday_tests superday_pdf)
    add_custom_command(TARGET superday_tests POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE_DIR:superday>/superday-pdf.exe"
                "$<TARGET_FILE_DIR:superday_tests>" VERBATIM)
    target_link_libraries(superday_tests PRIVATE advapi32 shell32 user32 dwmapi)
endif()

if(IC_HAVE_WHISPER)
    target_compile_definitions(superday_tests PRIVATE IC_HAVE_WHISPER=1)
    target_link_libraries(superday_tests PRIVATE whisper)
endif()

add_test(NAME superday_tests COMMAND superday_tests)
