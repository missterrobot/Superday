cmake_minimum_required(VERSION 3.21)

project(Superday
    VERSION 0.1.0
    DESCRIPTION "Native interview preparation and authorized live assistance"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "" FORCE)
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 Sql Network WebSockets Concurrent Test)
find_package(ZLIB REQUIRED)
if(WIN32)
    find_package(OpenSSL REQUIRED COMPONENTS Crypto)
endif()
qt_policy(SET QTP0001 NEW)
qt_policy(SET QTP0004 NEW)

enable_testing()

if(WIN32)
    find_package(OpenSSL REQUIRED)
endif()

set(WHISPER_ROOT "${CMAKE_SOURCE_DIR}/.deps/src/whisper.cpp")
if(GGML_CUDA AND NOT EXISTS "${WHISPER_ROOT}/CMakeLists.txt")
    message(FATAL_ERROR "Whisper CUDA requires whisper.cpp at ${WHISPER_ROOT}.")
endif()
if(EXISTS "${WHISPER_ROOT}/CMakeLists.txt")
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(WHISPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(WHISPER_BUILD_SERVER OFF CACHE BOOL "" FORCE)
    set(WHISPER_BUILD_IS_DEV OFF CACHE BOOL "" FORCE)
    add_subdirectory("${WHISPER_ROOT}" "${CMAKE_BINARY_DIR}/_whisper" EXCLUDE_FROM_ALL)
    set(IC_HAVE_WHISPER TRUE)
endif()

qt_standard_project_setup(REQUIRES 6.4)

add_subdirectory(src)
add_subdirectory(tests)
