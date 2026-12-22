add_library(superday_core STATIC
    app/QuestionBankModel.cpp
    account/DriveBackup.cpp
    account/WorkspaceBackup.cpp
    account/WorkspaceSync.cpp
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
    transcription/TranscriptVocabulary.cpp
    transcription/LiveWhisper.cpp
    acceleration/GpuSession.cpp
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
# Desktop clients identify the app publicly. Never put secrets in this target.
set(SUPERDAY_GOOGLE_CLIENT_ID "539452296319-1iqt5qeiacq018s2pk1sapcpv2h51g48.apps.googleusercontent.com" CACHE STRING "Public Google Desktop OAuth client ID")
if(SUPERDAY_GOOGLE_CLIENT_ID)
    if(NOT SUPERDAY_GOOGLE_CLIENT_ID MATCHES "^[a-zA-Z0-9_-]+[.]apps[.]googleusercontent[.]com$")
        message(FATAL_ERROR "Expected a Google Desktop client ID")
    endif()
    target_compile_definitions(superday_core PRIVATE SUPERDAY_GOOGLE_CLIENT_ID="${SUPERDAY_GOOGLE_CLIENT_ID}")
endif()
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
        Qt6::Concurrent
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
        platform/windows/WindowGraphics.cpp
        platform/windows/WasapiAudioCapture.cpp)
elseif(UNIX AND NOT APPLE)
    list(APPEND PLATFORM_SOURCES platform/linux/FilePicker.cpp platform/linux/PulseAudioCapture.cpp)
endif()

qt_add_executable(superday
    app/main.cpp
    app/AccountController.cpp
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

option(SUPERDAY_INTERNAL_TESTING "Skip per-call transcript confirmation in internal test builds" OFF)
if(SUPERDAY_INTERNAL_TESTING)
    set_property(SOURCE app/SpeechHistory.cpp APPEND PROPERTY COMPILE_DEFINITIONS SUPERDAY_INTERNAL_TESTING=1)
    # Keep the test binary separate from the input to the release packager.
    set_target_properties(superday PROPERTIES OUTPUT_NAME superday-internal)
endif()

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
set(SUPERDAY_UI
    GlassEdge ButtonSurface Glyph ActionButton StateBadge PanelTitle SettingsNav SettingsPicker LiveSession LiveSessionSkeleton QuestionBank
    RoutingSettings ModelList DiagnosticsPage StatusStrip)
foreach(component IN LISTS SUPERDAY_UI)
    list(APPEND SUPERDAY_UI_FILES ../qml/${component}.qml)
    set_source_files_properties(../qml/${component}.qml PROPERTIES QT_RESOURCE_ALIAS ${component}.qml)
endforeach()

qt_add_resources(superday_core "signin" PREFIX "/" BASE "../assets" FILES
    ../assets/superday.png
    ../assets/chatgpt-result.html)
qt_add_resources(superday "identity" PREFIX "/" BASE "../assets" FILES
    ../assets/button-glass.png
    ../assets/edge-glow.svg
    ../assets/brands/ollama.svg
    ../assets/brands/chatgpt.svg
    ../assets/brands/google.svg)

# Render the same paths in software and hardware Qt Quick backends.
function(provider_icon source variant color)
    set(svg "${CMAKE_CURRENT_SOURCE_DIR}/../assets/brands/${source}.svg")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${svg}")
    file(READ "${svg}" content)
    string(REGEX REPLACE "fill=\"#[a-fA-F0-9]+\"" "fill=\"${color}\"" content "${content}")
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/brands/${variant}.svg" "${content}")
endfunction()
provider_icon(chatgpt chatgpt-connected "#10a37f")
provider_icon(ollama ollama-installed "#efbb7f")
provider_icon(google google-white "#ffffff")
qt_add_resources(superday "provider_states" PREFIX "/brands" BASE "${CMAKE_CURRENT_BINARY_DIR}/brands" FILES
    "${CMAKE_CURRENT_BINARY_DIR}/brands/chatgpt-connected.svg"
    "${CMAKE_CURRENT_BINARY_DIR}/brands/ollama-installed.svg"
    "${CMAKE_CURRENT_BINARY_DIR}/brands/google-white.svg")

qt_add_qml_module(superday
    URI Superday
    VERSION 1.0
    NO_CACHEGEN
    QML_FILES
        ${SUPERDAY_UI_FILES}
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
    enable_language(RC)
    # Build against Windows' own metadata. No separate PDF runtime to install.
    file(TO_CMAKE_PATH "$ENV{SystemRoot}" windows_root)
    set(framework "${windows_root}/Microsoft.NET")
    set(winmd "${windows_root}/System32/WinMetadata")
    set(pdf_refs "")
    foreach(assembly System.Runtime System.Runtime.WindowsRuntime System.Runtime.InteropServices.WindowsRuntime)
        file(GLOB dll "${framework}/assembly/GAC_MSIL/${assembly}/v4.0_*/${assembly}.dll")
        if(NOT dll)
            message(FATAL_ERROR "Missing .NET Framework assembly ${assembly} for Windows PDF preview")
        endif()
        list(GET dll 0 dll)
        file(TO_NATIVE_PATH "${dll}" dll)
        list(APPEND pdf_refs "/reference:${dll}")
    endforeach()
    foreach(namespace Foundation Storage Data Graphics)
        file(TO_NATIVE_PATH "${winmd}/Windows.${namespace}.winmd" metadata)
        list(APPEND pdf_refs "/reference:${metadata}")
    endforeach()
    set(pdf_helper "${CMAKE_CURRENT_BINARY_DIR}/pdf/superday-pdf.exe")
    file(TO_NATIVE_PATH "${pdf_helper}" pdf_output)
    file(TO_NATIVE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/platform/windows/PdfPreview.cs" pdf_source)
    add_custom_command(OUTPUT "${pdf_helper}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/pdf"
        COMMAND "${framework}/Framework64/v4.0.30319/csc.exe" /nologo /target:winexe /optimize+
                "/out:${pdf_output}" ${pdf_refs} "${pdf_source}"
        DEPENDS platform/windows/PdfPreview.cs VERBATIM)
    add_custom_target(superday_pdf
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${pdf_helper}" "$<TARGET_FILE_DIR:superday>"
        DEPENDS "${pdf_helper}" VERBATIM)
    add_dependencies(superday superday_pdf)
    install(PROGRAMS "${pdf_helper}" DESTINATION bin)
    target_sources(superday PRIVATE platform/windows/Superday.rc)
    set_source_files_properties(platform/windows/Superday.rc PROPERTIES
        OBJECT_DEPENDS "${CMAKE_SOURCE_DIR}/assets/superday.ico")
    target_include_directories(superday PRIVATE "${CMAKE_SOURCE_DIR}/assets")
    target_link_libraries(superday PRIVATE ole32 oleaut32 uuid winmm comdlg32 mmdevapi shell32 dwmapi)
    set_target_properties(superday PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

target_include_directories(superday PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

install(TARGETS superday RUNTIME DESTINATION bin)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    install(FILES ../assets/superday.png DESTINATION share/icons/hicolor/512x512/apps)
    install(FILES ../assets/superday.desktop DESTINATION share/applications)
endif()
