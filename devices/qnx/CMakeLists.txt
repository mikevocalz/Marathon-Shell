cmake_minimum_required(VERSION 3.21)
project(MarathonScreen LANGUAGES CXX)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "QNX" AND NOT MARATHON_HOST_TEST)
    message(FATAL_ERROR "Use the QNX Qt kit or explicitly enable MARATHON_HOST_TEST.")
endif()
find_package(Qt6 6.4 REQUIRED COMPONENTS Quick)
set(CMAKE_AUTOMOC ON)
qt_add_executable(marathon-screen main.cpp)
target_link_libraries(marathon-screen PRIVATE Qt6::Quick)
get_filename_component(root "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(files devices/qnx/Home.qml devices/qnx/Action.qml devices/qnx/Keyboard.qml
    shell/qml/keyboard/Layouts/languages/en_US.json
    shell/qml/core/Clock.js shell/qml/core/LauncherGrid.js shell/qml/core/OverviewGrid.js
    shell/qml/ui/MLightField.qml shell/qml/ui/MFocusPlate.qml
    shell/qml/components/WheelNavigation.qml
    apps/calculator/Calculator.qml apps/calendar/CalendarLogic.js apps/notes/NotesStore.js)
foreach(app notes calculator clock calendar settings terminal)
    list(APPEND files apps/${app}/assets/icon.svg)
endforeach()
list(TRANSFORM files PREPEND "${root}/")
qt_add_resources(marathon-screen session PREFIX "/" BASE "${root}" FILES ${files})
install(TARGETS marathon-screen RUNTIME DESTINATION bin)
if(NOT CMAKE_CROSSCOMPILING)
    enable_testing()
    add_test(NAME ScreenSession COMMAND marathon-screen --self-test)
    set_tests_properties(ScreenSession PROPERTIES TIMEOUT 20
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
        FAIL_REGULAR_EXPRESSION "ReferenceError;TypeError;Binding loop;Unable to assign;failed to load")
endif()
