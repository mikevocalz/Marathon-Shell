# Browser plugin and optional NYC-Tron search surface

set(APP_NAME browser)

file(GLOB_RECURSE QML_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/*.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.js"
)
list(FILTER QML_FILES EXCLUDE REGEX "/(tests|tron)/")


set(SOURCES src/BrowserData.cpp src/BrowserData.h)

add_marathon_app(${APP_NAME}
    URI "MarathonApp.Browser"
    VERSION "1.0"
    QML_FILES ${QML_FILES}
    SOURCES ${SOURCES}
)

# Link WebEngine if available
if(HAVE_WEBENGINE)
    target_link_libraries(${APP_NAME} PRIVATE Qt6::WebEngineQuick)
    target_compile_definitions(${APP_NAME} PRIVATE HAVE_WEBENGINE)
endif()

install_keel_actions(${APP_NAME} keel-actions.json)

set(SHURI_RN_ROOT "" CACHE PATH "React Native QNX workspace with Qt Fabric and Hermes")
set(SHURI_TRON_ROOT "" CACHE PATH "Built NYC-Tron UI workspace")
if(CMAKE_SYSTEM_NAME STREQUAL "QNX" AND (NOT SHURI_RN_ROOT OR NOT SHURI_TRON_ROOT))
    message(FATAL_ERROR
        "The QNX browser requires SHURI_RN_ROOT and SHURI_TRON_ROOT for NYC-Tron controls.")
endif()
if(SHURI_RN_ROOT OR SHURI_TRON_ROOT)
    if(NOT EXISTS "${SHURI_RN_ROOT}/CMakeLists.txt" OR NOT EXISTS "${SHURI_TRON_ROOT}/packages/ui/dist")
        message(FATAL_ERROR "Shuri needs both SHURI_RN_ROOT and SHURI_TRON_ROOT")
    endif()
    if(NOT TARGET rnqnx_react_host)
        # The RN QNX workspace keeps its cross-built Hermes/Fabric graph
        # opt-in. Shuri is not a portable-JS fallback on QNX: configure the
        # native graph before adding the workspace so the browser surface is
        # backed by the real Qt host and Hermes runtime.
        if(CMAKE_SYSTEM_NAME STREQUAL "QNX")
            set(RNQNX_BUILD_HERMES_QNX ON CACHE BOOL
                "Build Hermes for Shuri's QNX Fabric surface" FORCE)
            set(RNQNX_BUILD_REACT_QNX ON CACHE BOOL
                "Build the React Native QNX host for Shuri" FORCE)
            set(RNQNX_FETCH_REACT_NATIVE_DEPS ON CACHE BOOL
                "Resolve React Native's pinned native dependencies for Shuri" FORCE)
        endif()
        set(CMAKE_POSITION_INDEPENDENT_CODE ON)
        add_subdirectory("${SHURI_RN_ROOT}" shuri-rn EXCLUDE_FROM_ALL)
    endif()
    if(NOT TARGET rnqnx_react_host)
        message(FATAL_ERROR "Enable the full Qt React host with Hermes in SHURI_RN_ROOT")
    endif()
    find_program(SHURI_NODE node REQUIRED)
    set(bundle "${CMAKE_CURRENT_BINARY_DIR}/tron/MarathonBrowser.hbc")
    file(GLOB inputs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tron/*.js" "${CMAKE_CURRENT_SOURCE_DIR}/tron/*.cjs")
    add_custom_command(OUTPUT "${bundle}"
        COMMAND "${SHURI_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tron/bundle.cjs"
                "${SHURI_RN_ROOT}" "${SHURI_TRON_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/tron"
        DEPENDS ${inputs} "${CMAKE_CURRENT_SOURCE_DIR}/components/StartLayout.js"
        VERBATIM)
    set_source_files_properties("${bundle}" PROPERTIES GENERATED TRUE QT_RESOURCE_ALIAS "MarathonBrowser.hbc")
    file(GLOB start_assets CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/start/*")
    qt_add_resources(browser shuri_start PREFIX "/shuri"
        BASE "${CMAKE_CURRENT_SOURCE_DIR}/assets/start" FILES ${start_assets})
    qt_add_resources(browser shuri_bundle PREFIX "/shuri" FILES "${bundle}")
    add_library(shuri_surface STATIC src/ShuriSurface.cpp)
    set_target_properties(shuri_surface PROPERTIES POSITION_INDEPENDENT_CODE ON AUTOMOC OFF)
    target_compile_definitions(shuri_surface PRIVATE QT_NO_KEYWORDS)
    target_compile_features(shuri_surface PRIVATE cxx_std_20)
    target_link_libraries(shuri_surface PRIVATE rnqnx_react_host Qt6::Quick)
    target_compile_definitions(browser PRIVATE SHURI_FABRIC)
    target_link_libraries(browser PRIVATE shuri_surface)
endif()
