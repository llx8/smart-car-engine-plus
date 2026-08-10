find_package(Threads REQUIRED)

add_executable(can_sim can_sim.cpp)
target_link_libraries(can_sim PRIVATE car_common Threads::Threads)

add_executable(car_ctl car_ctl.cpp)
target_link_libraries(car_ctl PRIVATE car_common)

# ── car_ai: 语音车控（本地意图 + 自建 vLLM 云端兜底） ──
find_package(CURL QUIET)
if(CURL_FOUND)
    add_executable(car_ai car_ai.cpp IntentParser.cpp CloudResponseParser.cpp)
    target_link_libraries(car_ai PRIVATE
        car_common
        ${CURL_LIBRARIES}
        nlohmann_json::nlohmann_json
    )
    target_include_directories(car_ai PRIVATE ${CURL_INCLUDE_DIRS})
    if(BUILD_ASR)
        target_sources(car_ai PRIVATE AudioCapture.cpp)
        target_compile_definitions(car_ai PRIVATE BUILD_ASR)
        target_include_directories(car_ai PRIVATE ${VOSK_INCLUDE_DIR})
        target_link_libraries(car_ai PRIVATE ${VOSK_LIBRARY})
        # 麦克风实时采集（PulseAudio simple API，存在则启用）
        find_library(PULSE_SIMPLE_LIBRARY pulse-simple)
        find_library(PULSE_LIBRARY pulse)
        if(PULSE_SIMPLE_LIBRARY AND PULSE_LIBRARY)
            target_compile_definitions(car_ai PRIVATE BUILD_ASR_MIC)
            target_link_libraries(car_ai PRIVATE
                ${PULSE_SIMPLE_LIBRARY} ${PULSE_LIBRARY})
            message(STATUS "libpulse-simple found — car_ai 支持 --asr mic")
        endif()
    endif()
else()
    message(STATUS "libcurl not found — skipping car_ai")
endif()
