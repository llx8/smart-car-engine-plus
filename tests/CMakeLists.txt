find_package(Threads REQUIRED)

add_executable(test_can_frame test_can_frame.cpp)
target_link_libraries(test_can_frame PRIVATE car_common GTest::gtest_main)
add_test(NAME test_can_frame COMMAND test_can_frame)

add_executable(test_car_msg test_car_msg.cpp)
target_link_libraries(test_car_msg PRIVATE car_common GTest::gtest_main)
add_test(NAME test_car_msg COMMAND test_car_msg)

add_executable(test_shm_layout test_shm_layout.cpp)
target_link_libraries(test_shm_layout PRIVATE car_common GTest::gtest_main)
add_test(NAME test_shm_layout COMMAND test_shm_layout)

add_executable(test_dtc_engine test_dtc_engine.cpp)
target_link_libraries(test_dtc_engine PRIVATE car_common GTest::gtest_main)
add_test(NAME test_dtc_engine COMMAND test_dtc_engine)

add_executable(test_seqlock test_seqlock.cpp)
target_link_libraries(test_seqlock PRIVATE car_common GTest::gtest_main Threads::Threads)
add_test(NAME test_seqlock COMMAND test_seqlock)

add_executable(test_intent_parser test_intent_parser.cpp
    ${CMAKE_SOURCE_DIR}/tools/IntentParser.cpp)
target_include_directories(test_intent_parser PRIVATE ${CMAKE_SOURCE_DIR}/tools)
target_link_libraries(test_intent_parser PRIVATE car_common GTest::gtest_main)
add_test(NAME test_intent_parser COMMAND test_intent_parser)

# 云端 LLM 响应解析 + schema 白名单校验（M5 纵深防御第二道）
add_executable(test_cloud_response test_cloud_response.cpp
    ${CMAKE_SOURCE_DIR}/tools/CloudResponseParser.cpp)
target_include_directories(test_cloud_response PRIVATE ${CMAKE_SOURCE_DIR}/tools)
target_link_libraries(test_cloud_response PRIVATE car_common nlohmann_json::nlohmann_json GTest::gtest_main)
add_test(NAME test_cloud_response COMMAND test_cloud_response)