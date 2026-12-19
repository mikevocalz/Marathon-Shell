add_library(r1mmkv STATIC
    core/CodedInputData.cpp core/CodedInputDataCrypt.cpp core/CodedOutputData.cpp
    core/InterProcessLock.cpp core/KeyValueHolder.cpp core/MMBuffer.cpp
    core/MMKV.cpp core/MMKVLog.cpp core/MMKV_IO.cpp core/MemoryFile.cpp
    core/MemoryFile_Linux.cpp core/MemoryFile_OSX.cpp core/MiniPBCoder.cpp core/PBUtility.cpp
    core/ThreadLock.cpp core/crc32/crc32_armv8.cpp
    core/aes/AESCrypt.cpp core/aes/openssl/openssl_aes_core.cpp
    core/aes/openssl/openssl_cfb128.cpp core/aes/openssl/openssl_md5_dgst.cpp
    core/aes/openssl/openssl_md5_one.cpp)
target_compile_definitions(r1mmkv PUBLIC FORCE_POSIX PRIVATE _QNX_SOURCE)
target_include_directories(r1mmkv PUBLIC core)
target_compile_features(r1mmkv PUBLIC cxx_std_20)
target_link_libraries(r1mmkv PUBLIC z)
set_target_properties(r1mmkv PROPERTIES AUTOMOC OFF POSITION_INDEPENDENT_CODE ON)
add_executable(mmkv-probe probe.cpp)
target_link_libraries(mmkv-probe PRIVATE r1mmkv)
# MMKV picks the platform code in its own headers. MemoryFile_Linux.cpp and
# crc32_armv8.cpp compile to nothing outside Linux. On AArch64 hosts, Linux and
# Apple alike, openssl_aes.h calls the ARMv8 AES assembly; QNX uses the C path.
if(NOT CMAKE_SYSTEM_NAME STREQUAL "QNX" AND CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
    target_sources(r1mmkv PRIVATE core/aes/openssl/openssl_aesv8-armx.S)
    # GNU as rejects aese/aesmc unless the crypto extension is selected;
    # Apple's assembler enables it by default.
    if(NOT APPLE)
        set_source_files_properties(core/aes/openssl/openssl_aesv8-armx.S
            PROPERTIES COMPILE_OPTIONS "-march=armv8-a+crypto")
    endif()
endif()
add_executable(mmkv-reopen reopen.cpp shell-store.h)
target_link_libraries(mmkv-reopen PRIVATE Qt6::Quick r1mmkv)
add_executable(journal-test journal-test.cpp)
target_link_libraries(journal-test PRIVATE Qt6::Core z)
if(NOT CMAKE_CROSSCOMPILING AND MARATHON_HOST_TEST)
    enable_language(C)
    set(board "${CMAKE_CURRENT_SOURCE_DIR}/../../../../physical")
    add_library(test-emmc STATIC ${board}/storage/mmkv-model.c ${board}/storage/msdc.c
        ${board}/storage/media.c ${board}/startup/boot_record.c)
    set_target_properties(test-emmc PROPERTIES AUTOMOC OFF)
    target_compile_definitions(test-emmc PRIVATE MARATHON_INTERNAL)
    target_compile_options(test-emmc PRIVATE -UNDEBUG)
    target_compile_definitions(mmkv-reopen PRIVATE R1_MODEL_MMIO)
    target_link_libraries(mmkv-reopen PRIVATE test-emmc)
endif()
