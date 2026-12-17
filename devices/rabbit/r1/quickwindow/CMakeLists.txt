# Qt 6 moved Window into QtQuick. Minimal QNX kits can omit the legacy
# import still used by the shell. Match qtdeclarative/src/quick/window.
cmake_minimum_required(VERSION 3.21)
project(MarathonQuickWindow LANGUAGES CXX)
find_package(Qt6 6.4 REQUIRED COMPONENTS Quick)
set(CMAKE_AUTOMOC ON)
set(module_dir "${CMAKE_CURRENT_BINARY_DIR}/QtQuick/Window")
qt_add_qml_module(quickwindow
    URI QtQuick.Window
    VERSION "${Qt6_VERSION_MAJOR}.${Qt6_VERSION_MINOR}"
    PAST_MAJOR_VERSIONS 2
    IMPORTS QtQuick/auto
    RESOURCE_PREFIX /qt-project.org/imports
    PLUGIN_TARGET quickwindow
    CLASS_NAME QtQuick_WindowPlugin
    NO_PLUGIN_OPTIONAL
    OUTPUT_DIRECTORY "${module_dir}"
    TYPEINFO quickwindow.qmltypes)
target_link_libraries(quickwindow PRIVATE Qt6::Quick)
install(TARGETS quickwindow LIBRARY DESTINATION qml/QtQuick/Window)
install(FILES "${module_dir}/qmldir" "${module_dir}/quickwindow.qmltypes"
        DESTINATION qml/QtQuick/Window)
