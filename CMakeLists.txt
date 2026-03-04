cmake_minimum_required(VERSION 3.20)
project(AudioWavesPlayer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(AW_USE_STATIC_RUNTIME "Use MSVC static runtime (/MT, /MTd)" ON)
set(FFMPEG_ROOT "" CACHE PATH "Path to FFmpeg with include/ and lib/")

if(MSVC AND AW_USE_STATIC_RUNTIME)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set(COMMON_SOURCES
    src/AudioAnalyzer.cpp
    src/Player.cpp
)

if(WIN32)
    add_executable(audiowaves WIN32
        src/main.cpp
        src/MainWindow.cpp
        src/WaveformRenderer.cpp
        ${COMMON_SOURCES}
    )

    target_include_directories(audiowaves PRIVATE include)

    find_path(FFMPEG_INCLUDE_DIR
        NAMES libavformat/avformat.h
        PATHS "${FFMPEG_ROOT}/include"
        NO_DEFAULT_PATH
    )

    find_library(AVFORMAT_LIB avformat PATHS "${FFMPEG_ROOT}/lib" NO_DEFAULT_PATH)
    find_library(AVCODEC_LIB avcodec PATHS "${FFMPEG_ROOT}/lib" NO_DEFAULT_PATH)
    find_library(AVUTIL_LIB avutil PATHS "${FFMPEG_ROOT}/lib" NO_DEFAULT_PATH)
    find_library(SWSCALE_LIB swscale PATHS "${FFMPEG_ROOT}/lib" NO_DEFAULT_PATH)
    find_library(SWRESAMPLE_LIB swresample PATHS "${FFMPEG_ROOT}/lib" NO_DEFAULT_PATH)

    if(NOT FFMPEG_INCLUDE_DIR OR NOT AVFORMAT_LIB OR NOT AVCODEC_LIB OR NOT AVUTIL_LIB OR NOT SWRESAMPLE_LIB)
        message(FATAL_ERROR "FFmpeg libs not found for Windows. Set -DFFMPEG_ROOT=... with include/ and lib/.")
    endif()

    target_include_directories(audiowaves PRIVATE "${FFMPEG_INCLUDE_DIR}")

    if(MINGW)
        target_link_options(audiowaves PRIVATE -municode)
    endif()

    target_link_libraries(audiowaves PRIVATE
        d2d1
        windowscodecs
        comdlg32
        winmm
        shlwapi
        ${AVFORMAT_LIB}
        ${AVCODEC_LIB}
        ${AVUTIL_LIB}
        ${SWSCALE_LIB}
        ${SWRESAMPLE_LIB}
        bcrypt
        ws2_32
        secur32
    )
else()
    add_executable(audiowaves
        src/main_linux.cpp
        ${COMMON_SOURCES}
    )

    target_include_directories(audiowaves PRIVATE include)

    find_package(PkgConfig REQUIRED)
    pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET
        libavformat
        libavcodec
        libavutil
        libswresample
    )

    target_link_libraries(audiowaves PRIVATE PkgConfig::FFMPEG pthread)
endif()

target_compile_definitions(audiowaves PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

if(MSVC)
    target_compile_options(audiowaves PRIVATE /W4 /permissive-)
else()
    target_compile_options(audiowaves PRIVATE -Wall -Wextra -Wpedantic)
endif()
