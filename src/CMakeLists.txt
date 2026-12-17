add_library(superday_core STATIC
    persistence/Database.cpp
    calendar/CalendarClient.cpp
    calendar/EventLinks.cpp
    calendar/ThankYou.cpp
    persistence/TrackerStore.cpp
    persistence/CalendarStore.cpp
    persistence/PlannerStore.cpp
    persistence/DebriefStore.cpp
    debrief/Debrief.cpp
    debrief/RoundBrief.cpp
    persistence/TranscriptStore.cpp
    security/InterviewVault.cpp
    documents/ZipArchive.cpp
    documents/DocumentExtractor.cpp
    jobs/UrlGuard.cpp
    jobs/JobText.cpp
    retrieval/Retriever.cpp
    conversation/Conversation.cpp
    conversation/TalkTrackTemplates.cpp
    conversation/CalculationCheck.cpp
    development/DevelopmentChecks.cpp
    transcription/TranscriptReconciler.cpp
    audio/AudioConvert.cpp
    ai/OpenAiClient.cpp
    ai/Pricing.cpp
    security/CredentialStore.cpp
    security/Redaction.cpp
    ai/OllamaClient.cpp
    ai/ChatGptAuth.cpp
    example/ExampleInterview.cpp
    example/ResourceDownloads.cpp
)

target_include_directories(superday_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
if(UNIX AND NOT APPLE)
    target_include_directories(superday_core PRIVATE
        "${CMAKE_SOURCE_DIR}/.deps/root/usr/include"
        "${CMAKE_SOURCE_DIR}/.deps/root/usr/include/x86_64-linux-gnu")
    target_link_directories(superday_core PUBLIC /usr/lib/x86_64-linux-gnu)
endif()
if(WIN32)
    target_link_libraries(superday_core PUBLIC OpenSSL::Crypto)
    if(MSVC)
        target_compile_options(superday_core PUBLIC /utf-8)
    endif()
    target_sources(superday_core PRIVATE
        platform/windows/InterviewKey.cpp
        platform/windows/WindowsCredentialStore.cpp)
    target_link_libraries(superday_core PRIVATE advapi32)
else()
    target_link_libraries(superday_core PUBLIC crypto)
    target_sources(superday_core PRIVATE platform/common/InterviewKey.cpp)
endif()
target_link_libraries(superday_core
    PUBLIC
        Qt6::Core
        Qt6::Gui
        Qt6::Sql
        Qt6::Network
        Qt6::WebSockets
        ZLIB::ZLIB
)

set(IC_STAGE "${CMAKE_SOURCE_DIR}/.deps/root/usr")
if(NOT WIN32 AND EXISTS "${IC_STAGE}/include/libsecret-1/libsecret/secret.h")
    target_compile_definitions(superday_core PUBLIC IC_HAVE_LIBSECRET=1)
    target_include_directories(superday_core PUBLIC
        "${IC_STAGE}/include/libsecret-1"
        "${IC_STAGE}/include/glib-2.0"
        "${IC_STAGE}/lib/x86_64-linux-gnu/glib-2.0/include")
    target_link_directories(superday_core PUBLIC "${IC_STAGE}/lib/x86_64-linux-gnu" /usr/lib/x86_64-linux-gnu)
    target_link_libraries(superday_core PUBLIC secret-1 glib-2.0 gobject-2.0 gio-2.0)
endif()

set(PLATFORM_SOURCES
    platform/common/PlatformInfo.cpp
    platform/common/AudioCapture.h)
if(WIN32)
    list(APPEND PLATFORM_SOURCES
        platform/windows/FilePicker.cpp
        platform/windows/WasapiAudioCapture.cpp)
elseif(UNIX AND NOT APPLE)
    list(APPEND PLATFORM_SOURCES platform/linux/FilePicker.cpp platform/linux/PulseAudioCapture.cpp)
endif()

qt_add_executable(superday
    app/main.cpp
    app/Backend.cpp
    app/BackendAi.cpp
    app/BackendNotes.cpp
    app/Development.cpp
    app/OpportunityTracker.cpp
    app/CalendarController.cpp
    app/DebriefController.cpp
    app/SpeechHistory.cpp
    transcription/TranscriptWriter.cpp
    audio/WhisperEngine.cpp
    ${PLATFORM_SOURCES}
)

if(IC_HAVE_WHISPER)
    target_compile_definitions(superday PRIVATE IC_HAVE_WHISPER=1)
    target_link_libraries(superday PRIVATE whisper)
    target_include_directories(superday PRIVATE "${WHISPER_ROOT}/include")
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Qt6DBus 6.4 QUIET CONFIG)
    if(TARGET Qt6::DBus)
        target_sources(superday PRIVATE platform/linux/KWinOverlay.cpp)
        target_link_libraries(superday PRIVATE Qt6::DBus)
        target_compile_definitions(superday PRIVATE IC_HAVE_KWIN_DBUS=1)
    endif()
endif()

set_source_files_properties(
    ../qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set_source_files_properties(
    ../qml/Main.qml PROPERTIES QT_RESOURCE_ALIAS Main.qml)
set_source_files_properties(
    ../qml/DevelopmentPage.qml PROPERTIES QT_RESOURCE_ALIAS DevelopmentPage.qml)
set_source_files_properties(
    ../qml/NotesOverlay.qml PROPERTIES QT_RESOURCE_ALIAS NotesOverlay.qml)
set_source_files_properties(
    ../qml/PreparationNotes.qml PROPERTIES QT_RESOURCE_ALIAS PreparationNotes.qml)
set_source_files_properties(
    ../qml/OverlayResize.qml PROPERTIES QT_RESOURCE_ALIAS OverlayResize.qml)
set_source_files_properties(
    ../qml/Overlay.qml PROPERTIES QT_RESOURCE_ALIAS Overlay.qml)
set_source_files_properties(
    ../qml/QuestionList.qml PROPERTIES QT_RESOURCE_ALIAS QuestionList.qml)
set_source_files_properties(
    ../qml/Theme.qml PROPERTIES QT_RESOURCE_ALIAS Theme.qml)
set_source_files_properties(
    ../qml/GlassCard.qml PROPERTIES QT_RESOURCE_ALIAS GlassCard.qml)
set_source_files_properties(
    ../qml/KaraokeLine.qml PROPERTIES QT_RESOURCE_ALIAS KaraokeLine.qml)
set_source_files_properties(
    ../qml/AppButton.qml PROPERTIES QT_RESOURCE_ALIAS AppButton.qml)
set_source_files_properties(
    ../qml/PageFrame.qml PROPERTIES QT_RESOURCE_ALIAS PageFrame.qml)
set_source_files_properties(
    ../qml/PageHeading.qml PROPERTIES QT_RESOURCE_ALIAS PageHeading.qml)
set_source_files_properties(
    ../qml/DiagRow.qml PROPERTIES QT_RESOURCE_ALIAS DiagRow.qml)

set_source_files_properties(../qml/OpportunityDashboard.qml PROPERTIES QT_RESOURCE_ALIAS OpportunityDashboard.qml)
set_source_files_properties(../qml/InterviewCalendar.qml PROPERTIES QT_RESOURCE_ALIAS InterviewCalendar.qml)
set_source_files_properties(../qml/InterviewRoles.qml PROPERTIES QT_RESOURCE_ALIAS InterviewRoles.qml)
set_source_files_properties(../qml/EventEditor.qml PROPERTIES QT_RESOURCE_ALIAS EventEditor.qml)
set_source_files_properties(../qml/EventLinks.qml PROPERTIES QT_RESOURCE_ALIAS EventLinks.qml)
set_source_files_properties(../qml/TrackerDialogs.qml PROPERTIES QT_RESOURCE_ALIAS TrackerDialogs.qml)
set_source_files_properties(../qml/TranscriptCapture.qml PROPERTIES QT_RESOURCE_ALIAS TranscriptCapture.qml)
set_source_files_properties(../qml/CalendarDialog.qml PROPERTIES QT_RESOURCE_ALIAS CalendarDialog.qml)
set_source_files_properties(../qml/GoogleSettings.qml PROPERTIES QT_RESOURCE_ALIAS GoogleSettings.qml)
set_source_files_properties(../qml/ThankYouDialog.qml PROPERTIES QT_RESOURCE_ALIAS ThankYouDialog.qml)
set_source_files_properties(../qml/DebriefDialog.qml PROPERTIES QT_RESOURCE_ALIAS DebriefDialog.qml)
set_source_files_properties(../qml/RoundBriefDialog.qml PROPERTIES QT_RESOURCE_ALIAS RoundBriefDialog.qml)
set_source_files_properties(../qml/TranscriptDialog.qml PROPERTIES QT_RESOURCE_ALIAS TranscriptDialog.qml)
qt_add_qml_module(superday
    URI Superday
    VERSION 1.0
    NO_CACHEGEN
    QML_FILES
        ../qml/Main.qml
        ../qml/InterviewCalendar.qml
        ../qml/InterviewRoles.qml
        ../qml/EventEditor.qml
        ../qml/EventLinks.qml
        ../qml/CalendarDialog.qml
        ../qml/GoogleSettings.qml
        ../qml/ThankYouDialog.qml
        ../qml/DebriefDialog.qml
        ../qml/RoundBriefDialog.qml
        ../qml/TranscriptDialog.qml
        ../qml/TranscriptCapture.qml
        ../qml/OpportunityDashboard.qml
        ../qml/TrackerDialogs.qml
        ../qml/DevelopmentPage.qml
        ../qml/NotesOverlay.qml
        ../qml/PreparationNotes.qml
        ../qml/OverlayResize.qml
        ../qml/Overlay.qml
        ../qml/QuestionList.qml
        ../qml/Theme.qml
        ../qml/GlassCard.qml
        ../qml/KaraokeLine.qml
        ../qml/AppButton.qml
        ../qml/PageFrame.qml
        ../qml/PageHeading.qml
        ../qml/DiagRow.qml
)


target_link_libraries(superday
    PRIVATE
        superday_core
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::Concurrent
)

if(NOT WIN32 AND EXISTS "${IC_STAGE}/include/pulse/pulseaudio.h")
    target_compile_definitions(superday PRIVATE IC_HAVE_PULSE=1)
    target_include_directories(superday PRIVATE "${IC_STAGE}/include")
    target_link_directories(superday PRIVATE "${IC_STAGE}/lib/x86_64-linux-gnu" /usr/lib/x86_64-linux-gnu)
    target_link_libraries(superday PRIVATE pulse)
endif()

if(WIN32)
    target_link_libraries(superday PRIVATE ole32 oleaut32 uuid winmm comdlg32 mmdevapi shell32)
    set_target_properties(superday PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

target_include_directories(superday PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

install(TARGETS superday RUNTIME DESTINATION bin)
