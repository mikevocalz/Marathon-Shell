cmake_minimum_required(VERSION 3.21)
project(MarathonRabbitR1 LANGUAGES C CXX ASM)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "QNX")
    option(MARATHON_HOST_TEST "Build the isolated R1 Qt test shell" ON)
endif()
enable_testing()
add_subdirectory(src/devices/qnx)

set(r1 src/devices/qnx)
option(R1_POLICY_PREFLIGHT "Build the read-only QNX production policy preflight" OFF)
if(R1_POLICY_PREFLIGHT)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "QNX")
        message(FATAL_ERROR "R1_POLICY_PREFLIGHT requires the QNX SDK and libsecpol")
    endif()
    add_executable(r1-policy-preflight tools/r1-policy-preflight.c)
    target_compile_definitions(r1-policy-preflight PRIVATE _QNX_SOURCE)
    target_compile_features(r1-policy-preflight PRIVATE c_std_11)
    target_compile_options(r1-policy-preflight PRIVATE -Wall -Wextra -Werror)
    target_link_libraries(r1-policy-preflight PRIVATE secpol)
endif()
if(NOT CMAKE_CROSSCOMPILING AND MARATHON_HOST_TEST)
    add_executable(r1-policy-preflight-test tools/r1-policy-preflight.c)
    target_compile_definitions(r1-policy-preflight-test PRIVATE R1_POLICY_TEST)
    target_compile_features(r1-policy-preflight-test PRIVATE c_std_11)
    target_compile_options(r1-policy-preflight-test PRIVATE -UNDEBUG -Wall -Wextra -Werror)
    add_test(NAME R1PolicyPreflight COMMAND r1-policy-preflight-test)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "QNX")
    add_executable(lease-dns network/lease-dns.c)
    target_compile_definitions(lease-dns PRIVATE _QNX_SOURCE)
    target_link_libraries(lease-dns PRIVATE socket)
    add_executable(sync-clock sync-clock.c)
    target_compile_definitions(sync-clock PRIVATE _QNX_SOURCE)
    target_link_libraries(sync-clock PRIVATE socket)
endif()

set(R1_AMP_PROFILE "" CACHE FILEPATH "Verified R1 aw87xxx_acf.bin for the board driver build")
if(R1_AMP_PROFILE)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "QNX")
        message(FATAL_ERROR "The physical drivers require the QNX AArch64 toolchain")
    endif()
    find_program(R1_PYTHON python3 REQUIRED NO_CMAKE_FIND_ROOT_PATH)
    set(generator "${CMAKE_CURRENT_SOURCE_DIR}/${r1}/audio/profile.py")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${generator}" "${R1_AMP_PROFILE}")
    execute_process(COMMAND "${R1_PYTHON}" "${generator}" "${R1_AMP_PROFILE}"
        OUTPUT_FILE "${CMAKE_CURRENT_BINARY_DIR}/profile.inc" COMMAND_ERROR_IS_FATAL ANY)
    set(driver_sources
        workers.c audio/board-audio.c audio/service.c audio/afe.c audio/amp-bus.c
        audio/codec.c audio/amp.c audio/sound.c power/thermal.c
        camera/motor-gpio.c camera/motor.c camera/channel.c camera/publisher.c
        camera/preview.c camera/m4u-tables.c camera/m4u-service.c camera/m4u-range.c
        camera/m4u-fault.c camera/board.c camera/bus.c camera/capture.c camera/dma.c
        camera/irq.c camera/irq-fdt.c camera/power.c camera/power-fdt.c
        camera/receiver.c camera/receiver-fdt.c radio/scan-service.c radio/firmware-set.c
        radio/board-radio.c radio/conn-power.c radio/conn-io.c radio/board-files.c radio/domain.c radio/stage.c radio/pda.c radio/stp.c radio/btif.c radio/gen4m.c
        radio/download.c radio/axi.c radio/qwdi-control.c radio/tap.c radio/join.c radio/capability.c radio/scan.c radio/startup.c radio/discovery.c radio/qwdi-scan.c
        radio/qnx-memory.c radio/resources.c radio/calibration.c radio/nvdata.c radio/r1-wmt.c)
    list(TRANSFORM driver_sources PREPEND "${r1}/")
    add_library(marathon-r1 STATIC ${driver_sources} physical/storage/media.c
        physical/storage/msdc.c physical/startup/boot_record.c physical/sidekey.c)
    target_compile_definitions(marathon-r1 PRIVATE _QNX_SOURCE R1_NVDATA_READ=1
        R1_CAMERA_BOARD R1_CAMERA_DMA R1_CAMERA_POWER R1_CAMSV_IRQ R1_CAM_I2C2
        R1_CAMSV_CAPTURE R1_POWER_SAMPLES R1_SIDEKEY_PHYSICAL R1_AUDIO_PMIC R1_RADIO_PMIC)
    target_compile_features(marathon-r1 PRIVATE c_std_11)
    target_compile_options(marathon-r1 PRIVATE -Wall -Wextra -Werror)
    target_include_directories(marathon-r1 PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${r1}/camera"
        "$ENV{QNX_TARGET}/usr/include/libfdt")
    add_executable(radio-report ${r1}/radio/radio-report.c ${r1}/radio/qnx-memory.c ${r1}/radio/resources.c)
    target_compile_definitions(radio-report PRIVATE _QNX_SOURCE)
    target_include_directories(radio-report PRIVATE "$ENV{QNX_TARGET}/usr/include/libfdt")
    target_link_libraries(radio-report PRIVATE "$ENV{QNX_TARGET}/aarch64le/usr/lib/libfdt.a")
    add_executable(board-link ${r1}/camera/link.c)
    target_compile_definitions(board-link PRIVATE _QNX_SOURCE)
    target_link_libraries(board-link PRIVATE -Wl,--whole-archive marathon-r1 -Wl,--no-whole-archive fdt z crypto m socket)
    if(R1_GUEST_TESTS)
        add_executable(emi-test physical/startup/radio-emi-test.c physical/startup/radio-emi.c)
        target_compile_options(emi-test PRIVATE -UNDEBUG -Wall -Wextra -Werror)
        foreach(test IN ITEMS discovery-test board-radio-test qwdi-scan-test data-test join-test tap-test channel-test qwdi-control-test qnx-memory-test conn-power-test conn-io-test)
            add_executable(${test} ${r1}/radio/${test}.c)
            target_compile_definitions(${test} PRIVATE _QNX_SOURCE R1_NVDATA_READ=1)
            # These register fixtures use assert() even in Release guest images.
            target_include_directories(${test} PRIVATE "$ENV{QNX_TARGET}/usr/include/libfdt")
            target_compile_options(${test} PRIVATE -UNDEBUG -Wall -Wextra -Werror)
            target_link_libraries(${test} PRIVATE marathon-r1 fdt z crypto socket)
        endforeach()
    endif()
endif()

if(NOT CMAKE_CROSSCOMPILING AND MARATHON_HOST_TEST)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_executable(lease-dns-test network/lease-dns.c)
    target_compile_definitions(lease-dns-test PRIVATE R1_LEASE_TEST)
    add_test(NAME LeaseDNS COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-lease.py" "$<TARGET_FILE:lease-dns-test>")
    add_test(NAME UserdataImage COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/prepare-userdata.py" "$<TARGET_FILE:mmkv-reopen>")
endif()

# Reuse the trusted worker ID when building alongside the QuickJS guard.
if(CMAKE_SYSTEM_NAME STREQUAL "QNX")
    if(DEFINED R1_SERVICE_POLICY_ID)
        set(_r1_service_policy_id "${R1_SERVICE_POLICY_ID}")
    else()
        # Resolve inheritance on every configure; do not cache the worker ID.
        set(_r1_service_policy_id "${R1_WORKER_POLICY_ID}")
    endif()
    if(R1_ALLOW_UNCONFINED_SERVICES_DEV AND "${_r1_service_policy_id}" STREQUAL "")
        message(WARNING "Development only: service policy enforcement disabled")
    else()
        string(LENGTH "${_r1_service_policy_id}" policy_length)
        if(NOT policy_length EQUAL 10 OR NOT _r1_service_policy_id MATCHES "^0x[89A-Fa-f][0-9a-fA-F]+$")
            message(FATAL_ERROR "Set R1_SERVICE_POLICY_ID to a reviewed immutable QNX policy ID")
        endif()
        if(NOT "${R1_WORKER_POLICY_ID}" STREQUAL "" AND
           NOT "${R1_WORKER_POLICY_ID}" STREQUAL "${_r1_service_policy_id}")
            message(FATAL_ERROR "Service and page worker policies must match")
        endif()
        foreach(service marathon-screen lease-dns sync-clock)
            target_compile_definitions(${service} PRIVATE _QNX_SOURCE R1_SERVICE_POLICY_ID=${_r1_service_policy_id})
            target_link_libraries(${service} PRIVATE secpol)
        endforeach()
    endif()
elseif(MARATHON_HOST_TEST)
    add_executable(r1-service-policy-test tests/service-policy.c)
    target_compile_options(r1-service-policy-test PRIVATE -UNDEBUG -Wall -Wextra -Werror)
    add_test(NAME R1ServicePolicy COMMAND r1-service-policy-test)
endif()
