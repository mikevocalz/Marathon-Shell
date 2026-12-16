# QTBUG-152699 on stock Qt 6.12.1 skips calls with omitted arguments.
# Follow Marathon upstream #390 for Keel only. The v2 package pins an older
# runtime. Alpine edge CI has the affected library until the Qt 6.12.2 fix.
function(marathon_keel_bytecode directory)
    get_property(targets DIRECTORY "${directory}" PROPERTY BUILDSYSTEM_TARGETS)
    foreach(target IN LISTS targets)
        get_target_property(uri "${target}" QT_QML_MODULE_URI)
        if(uri)
            set_property(TARGET "${target}" APPEND PROPERTY QT_QMLCACHEGEN_ARGUMENTS --only-bytecode)
        endif()
    endforeach()
    get_property(children DIRECTORY "${directory}" PROPERTY SUBDIRECTORIES)
    foreach(child IN LISTS children)
        marathon_keel_bytecode("${child}")
    endforeach()
endfunction()
marathon_keel_bytecode("${CMAKE_CURRENT_SOURCE_DIR}")
