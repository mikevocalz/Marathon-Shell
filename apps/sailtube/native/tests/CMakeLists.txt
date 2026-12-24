cmake_minimum_required(VERSION 3.21)
project(SailTubeNative LANGUAGES CXX)
# The Qt half of the native objects, without React Native: it needs only Qt.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Quick Multimedia Network Test)
add_executable(engine-test EngineTest.cpp ../cpp/PlaybackEngine.cpp ../cpp/PcmRoute.cpp
    ../cpp/VideoItem.cpp ../cpp/HttpClient.cpp)
target_compile_options(engine-test PRIVATE -Wall -Wextra -Werror)
target_link_libraries(engine-test PRIVATE Qt6::Quick Qt6::Multimedia Qt6::Network Qt6::Test)
enable_testing()
add_test(NAME SailTubeEngine COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/with-media.sh
    ${CMAKE_CURRENT_BINARY_DIR}/media $<TARGET_FILE:engine-test>)
