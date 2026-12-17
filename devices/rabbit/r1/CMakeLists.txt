# Standalone Qt target for host and Qt for QNX kits. No Linux service dependencies.
cmake_minimum_required(VERSION 3.21)
project(MarathonCompactProbe LANGUAGES CXX)
option(MARATHON_REQUIRE_QNX "Reject a host kit when building a QNX probe" OFF)
if(MARATHON_REQUIRE_QNX AND NOT CMAKE_SYSTEM_NAME STREQUAL "QNX")
    message(FATAL_ERROR "A QNX toolchain is required. Use qt-cmake from the target QNX kit.")
endif()
find_package(Qt6 6.4 REQUIRED COMPONENTS Quick)
qt_add_executable(marathon-compact-probe main.cpp)
target_link_libraries(marathon-compact-probe PRIVATE Qt6::Quick)
get_filename_component(root "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
set(resources
    "${CMAKE_CURRENT_SOURCE_DIR}/Preview.qml"
    "${root}/shell/qml/core/LauncherGrid.js"
    "${root}/shell/qml/ui/MFocusPlate.qml"
    "${root}/shell/qml/ui/MLightField.qml"
    "${root}/shell/qml/components/WheelNavigation.qml")
foreach(app phone messages email calendar camera gallery music clock notes maps calculator settings terminal)
    list(APPEND resources "${root}/apps/${app}/assets/icon.svg")
endforeach()
qt_add_resources(marathon-compact-probe compact PREFIX "/" BASE "${root}" FILES ${resources})
install(TARGETS marathon-compact-probe RUNTIME DESTINATION bin)
include(CTest)
if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING)
    add_test(NAME CompactInput COMMAND marathon-compact-probe --self-test)
    set_tests_properties(CompactInput PROPERTIES TIMEOUT 15
        FAIL_REGULAR_EXPRESSION "Model size of -;QQmlApplicationEngine failed;ReferenceError;TypeError"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
endif()
