cmake_minimum_required(VERSION 3.16)
project(smart_car_engine VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

cmake_policy(SET CMP0135 NEW)

# 模块开关 — 开发哪个开哪个，增量构建
option(BUILD_CAR_CORE     "Build car_core main process"        ON)
option(BUILD_ACTUATOR_SRV "Build actuator_srv service"         OFF)
option(BUILD_TOOLS        "Build tools (can_sim / car_ctl)"    ON)
option(BUILD_DASHBOARD    "Build Qt5 dashboard"                ON)
option(BUILD_TESTS        "Build unit tests"                   ON)
option(BUILD_ASR          "Build offline ASR (Vosk)"           OFF)

# Vosk 离线语音识别：不强制 FetchContent（模型文件大），
# 手动下载预编译库解压到 third_party/vosk/ 即可
if(BUILD_ASR)
    # 按目标架构选库目录，避免交叉编译时误选 x86_64 库
    if(CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64")
        set(VOSK_ARCH_DIR vosk-linux-aarch64-0.3.45)
    else()
        set(VOSK_ARCH_DIR vosk-linux-x86_64-0.3.45)
    endif()
    # NO_CMAKE_FIND_ROOT_PATH：third_party 在源码树（宿主机文件系统），
    # 交叉编译时不受 sysroot 查找限制
    find_path(VOSK_INCLUDE_DIR vosk_api.h
        PATHS ${CMAKE_SOURCE_DIR}/third_party/vosk
        PATH_SUFFIXES ${VOSK_ARCH_DIR}
        NO_CMAKE_FIND_ROOT_PATH
    )
    find_library(VOSK_LIBRARY vosk
        PATHS ${CMAKE_SOURCE_DIR}/third_party/vosk
        PATH_SUFFIXES ${VOSK_ARCH_DIR}
        NO_CMAKE_FIND_ROOT_PATH
    )
    if(NOT VOSK_INCLUDE_DIR OR NOT VOSK_LIBRARY)
        message(FATAL_ERROR
            "BUILD_ASR=ON 但未找到 Vosk。请下载预编译库解压到 third_party/vosk/：\n"
            "  x86_64: https://github.com/alphacep/vosk-api/releases/download/v0.3.45/vosk-linux-x86_64-0.3.45.zip\n"
            "  aarch64: https://github.com/alphacep/vosk-api/releases/download/v0.3.45/vosk-linux-aarch64-0.3.45.zip\n"
            "中文模型（约40MB）解压到 models/：\n"
            "  https://alphacephei.com/vosk/models/vosk-model-small-cn-0.22.zip"
        )
    endif()
    message(STATUS "Vosk found: ${VOSK_LIBRARY}")
endif()

# nlohmann/json (car_ai)
if(BUILD_TOOLS)
    find_package(nlohmann_json QUIET)
    if(NOT nlohmann_json_FOUND)
        message(STATUS "nlohmann_json not found, fetching for car_ai...")
        FetchContent_Declare(nlohmann_json
            URL https://github.com/nlohmann/json/archive/refs/tags/v3.11.3.zip
        )
        FetchContent_MakeAvailable(nlohmann_json)
    endif()
endif()

add_subdirectory(common)

if(BUILD_CAR_CORE)
    add_subdirectory(car_core)
endif()

if(BUILD_ACTUATOR_SRV)
    add_subdirectory(actuator_srv)
endif()

if(BUILD_TOOLS)
    add_subdirectory(tools)
endif()

if(BUILD_DASHBOARD)
    find_package(Qt5 QUIET COMPONENTS Widgets Core)
    if(Qt5_FOUND)
        add_subdirectory(car_dashboard)
    else()
        message(STATUS "Qt5 not found — skipping car_dashboard")
    endif()
endif()

option(BUILD_TESTS "Build unit tests" ON)
if(BUILD_TESTS)
    enable_testing()

    # 优先使用系统安装的 GTest（apt install libgtest-dev）
    find_package(GTest QUIET)
    if(GTest_FOUND)
        message(STATUS "GTest found on system")
    else()
        message(STATUS "GTest not found, fetching...")
        FetchContent_Declare(googletest
            URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
        )
        FetchContent_MakeAvailable(googletest)
    endif()

    add_subdirectory(tests)
endif()
