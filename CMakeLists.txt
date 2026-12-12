cmake_minimum_required(VERSION 3.22)

option(EBOOT_TOOLS_ONLY "Configure only host tools (img4, logo)" OFF)

# Cross toolchain setup
set(EMEX64_TOOLCHAIN    "${CMAKE_CURRENT_SOURCE_DIR}/../EmexToolchain" CACHE PATH "Path to EmexToolchain root")
set(EMEX64_LLVM         "${EMEX64_TOOLCHAIN}/llvm/install/bin")
set(EMEX64_CC           "${EMEX64_LLVM}/clang")
set(EMEX64_LD           "${EMEX64_LLVM}/ld.lld")
set(EMEX64_OBJCOPY      "${EMEX64_LLVM}/llvm-objcopy")
set(EMEX64_RT_LIB       "${EMEX64_TOOLCHAIN}/llvm/install/lib/emex64/libclang_rt.builtins-softfp.a")

if(EBOOT_TOOLS_ONLY)
    project(eBoot C)
    set(HOST_CC "${CMAKE_C_COMPILER}" CACHE STRING "Host C compiler for build tools")
else()
    if(NOT CMAKE_TOOLCHAIN_FILE)
        set(CMAKE_SYSTEM_NAME Generic)
        set(CMAKE_SYSTEM_PROCESSOR emex64)
        set(CMAKE_C_COMPILER "${EMEX64_CC}")
        set(CMAKE_ASM_COMPILER "${EMEX64_CC}")
        set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
    endif()

    # eBoot itself
    project(eBoot C ASM)

    set(CMAKE_C_LINK_EXECUTABLE   "${EMEX64_LD} <LINK_FLAGS> <OBJECTS> -o <TARGET> <LINK_LIBRARIES>")
    set(CMAKE_ASM_LINK_EXECUTABLE "${EMEX64_LD} <LINK_FLAGS> <OBJECTS> -o <TARGET> <LINK_LIBRARIES>")
    set(HOST_CC                   "clang" CACHE STRING "Host C compiler for build tools")
endif()

set(BUILD_STYLE "DEVELOPMENT" CACHE STRING "Build style (DEVELOPMENT or RELEASE)")
set_property(CACHE BUILD_STYLE PROPERTY STRINGS DEVELOPMENT RELEASE)

if(BUILD_STYLE STREQUAL "RELEASE")
    set(STYLE_DEFINES BUILD_STYLE_RELEASE=1 BUILD_STYLE_DEVELOPMENT=0)
elseif(BUILD_STYLE STREQUAL "DEVELOPMENT")
    set(STYLE_DEFINES BUILD_STYLE_DEVELOPMENT=1 BUILD_STYLE_RELEASE=0)
else()
    message(FATAL_ERROR "Invalid BUILD_STYLE '${BUILD_STYLE}'; expected DEVELOPMENT or RELEASE")
endif()

set(LOGO_PNG            "${CMAKE_CURRENT_SOURCE_DIR}/logo.png" CACHE FILEPATH "Boot logo PNG")
set(LOGO_SIZE           "128" CACHE STRING "Boot logo dimension")
set(IMG4_KEYS           "$ENV{HOME}/.emexlabs/img4" CACHE PATH "Directory holding IMG4 signing keys")
set(EXTRA_DISK_FILES    "" CACHE STRING "Additional files to copy into disk.img")
set(EXTRA_BOOT_IM4P     "" CACHE STRING "Additional normal boot IM4P components")
set(EXTRA_RESTORE_IM4P  "" CACHE STRING "Additional restore IM4P components")

# Output directories
set(GEN_INCLUDE_DIR "${CMAKE_BINARY_DIR}/include")
set(TOOLS_DIR       "${CMAKE_BINARY_DIR}/tools")
set(ELF_DIR         "${CMAKE_BINARY_DIR}/elf")
set(BIN_DIR         "${CMAKE_BINARY_DIR}/bin")
set(IM4P_DIR        "${CMAKE_BINARY_DIR}/im4p")
set(IMG4_DIR        "${CMAKE_BINARY_DIR}/img4")
set(IM4M_DIR        "${CMAKE_BINARY_DIR}/im4m")

file(MAKE_DIRECTORY
    "${GEN_INCLUDE_DIR}/loader"
    "${TOOLS_DIR}"
    "${ELF_DIR}"
    "${BIN_DIR}"
    "${IM4P_DIR}"
    "${IMG4_DIR}"
    "${IM4M_DIR}"
)

function(img4_pack_elf NAME TYPE DESCRIPTION)
    set(BIN  "${BIN_DIR}/${NAME}.bin")
    set(IM4P "${IM4P_DIR}/${NAME}.im4p")

    add_custom_command(
        OUTPUT "${BIN}"
        COMMAND "${EMEX64_OBJCOPY}"
                -O binary
                "$<TARGET_FILE:${NAME}.elf>"
                "${BIN}"
        DEPENDS ${NAME}.elf
        COMMENT "Creating ${BIN}"
        VERBATIM
    )

    add_custom_command(
        OUTPUT "${IM4P}"
        COMMAND "${IMG4_TOOL}" pack
                "${TYPE}" "${DESCRIPTION}"
                "${BIN}" "${IM4P}"
        DEPENDS "${BIN}" "${IMG4_TOOL}"
        COMMENT "Packing ${IM4P}"
        VERBATIM
    )
endfunction()

function(img4_manifest NAME)
    set(IM4M "${IM4M_DIR}/${NAME}.im4m")

    add_custom_command(
        OUTPUT "${IM4M}"
        COMMAND sh -c
                "tool=\"$1\"; ecid=$(cat \"$2\") || exit 1; shift 2; exec \"$tool\" --ecid \"$ecid\" manifest \"$@\""
                sh "${IMG4_TOOL}" "${ECID_FILE}"
                "${IMG4_KEYS}" "${IM4M}" ${ARGN}
        DEPENDS
            ${ARGN}
            "${IMG4_TOOL}"
            "${SIGNING_KEY}"
            "${IMG4_KEYS}/root.der"
            "${IMG4_KEYS}/ca.der"
            "${IMG4_KEYS}/signing.der"
            "${KEYS_STAMP}"
            "${ECID_FILE}"
        COMMENT "Signing manifest ${IM4M}"
        VERBATIM
    )
endfunction()

function(img4_stitch NAME MANIFEST)
    set(IM4P "${IM4P_DIR}/${NAME}.im4p")
    set(IM4M "${IM4M_DIR}/${MANIFEST}.im4m")
    set(IMG4 "${IMG4_DIR}/${NAME}.img4")

    add_custom_command(
        OUTPUT "${IMG4}"
        COMMAND sh -c
                "\"${IMG4_TOOL}\" --ecid $(cat \"${ECID_FILE}\") stitch \"${IMG4_KEYS}\" \"${IM4P}\" \"${IM4M}\" \"${IMG4}\""
        DEPENDS
            "${IM4P}"
            "${IM4M}"
            "${IMG4_TOOL}"
            "${IMG4_KEYS}/root.der"
            "${ECID_FILE}"
        COMMENT "Stitching ${IMG4}"
        VERBATIM
    )
endfunction()

set(COMMON_INCLUDE_DIRS
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${GEN_INCLUDE_DIR}"
    "${EMEX64_TOOLCHAIN}/EmexToolchain/include/public"
)

file(GLOB_RECURSE PROJECT_HEADERS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/include/*.h")
file(GLOB_RECURSE IMG4_TOOL_HEADERS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/img4/*.h")
file(GLOB_RECURSE LIBIMG4PQ_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/lib/libimg4pq/CMakeLists.txt"
    "${CMAKE_CURRENT_SOURCE_DIR}/lib/libimg4pq/src/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/lib/libimg4pq/include/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/lib/mldsa/mldsa/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/lib/mldsa/mldsa/*.h"
)

# Host tools
find_program(HOST_PKG_CONFIG NAMES pkg-config
    HINTS
        /opt/homebrew/bin
        /usr/local/bin
    REQUIRED
)

set(ENV{PKG_CONFIG_PATH} "/opt/homebrew/opt/openssl@3/lib/pkgconfig:/opt/homebrew/opt/json-c/lib/pkgconfig:/opt/homebrew/opt/sqlite/lib/pkgconfig:/opt/homebrew/opt/curl/lib/pkgconfig:/usr/local/opt/openssl@3/lib/pkgconfig:/usr/local/opt/json-c/lib/pkgconfig:/usr/local/opt/sqlite/lib/pkgconfig:/usr/local/opt/curl/lib/pkgconfig:$ENV{PKG_CONFIG_PATH}")

set(IMG4_PACKAGES
    libmicrohttpd
    libplist-2.0
    libzip
    libcrypto
    libssl
    json-c
    sqlite3
    libcurl
)

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env
            PKG_CONFIG_ALLOW_SYSTEM_CFLAGS=1
            "${HOST_PKG_CONFIG}" --cflags
            ${IMG4_PACKAGES}
    OUTPUT_VARIABLE IMG4_CFLAGS
    OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY
)

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env
            PKG_CONFIG_ALLOW_SYSTEM_LIBS=1
            "${HOST_PKG_CONFIG}" --libs
            ${IMG4_PACKAGES}
    OUTPUT_VARIABLE IMG4_LIBS
    OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY
)

separate_arguments(IMG4_CFLAGS NATIVE_COMMAND "${IMG4_CFLAGS}")
separate_arguments(IMG4_LIBS NATIVE_COMMAND "${IMG4_LIBS}")

# Host build of libimg4pq (with keygen + signing enabled for img4 CLI)
set(MLDSA_DIR          "${CMAKE_CURRENT_SOURCE_DIR}/lib/mldsa/mldsa")
set(HOST_LIBIMG4PQ_DIR "${TOOLS_DIR}/libimg4pq")
set(HOST_LIBIMG4PQ_A   "${HOST_LIBIMG4PQ_DIR}/liblibimg4pq.a")
set(HOST_MLDSA87_A     "${HOST_LIBIMG4PQ_DIR}/libmldsa87.a")

add_custom_command(
    OUTPUT "${HOST_LIBIMG4PQ_A}" "${HOST_MLDSA87_A}"
    COMMAND "${CMAKE_COMMAND}"
            -S "${CMAKE_CURRENT_SOURCE_DIR}/lib/libimg4pq"
            -B "${HOST_LIBIMG4PQ_DIR}"
            -DCMAKE_C_COMPILER=${HOST_CC}
            -DLIBIMG4PQ_FREESTANDING=OFF
            -DLIBIMG4PQ_VERIFY_ONLY=OFF
    COMMAND "${CMAKE_COMMAND}" --build "${HOST_LIBIMG4PQ_DIR}"
    DEPENDS ${LIBIMG4PQ_FILES}
    COMMENT "Building host libimg4pq"
    VERBATIM
)

set(IMG4_TOOL "${TOOLS_DIR}/img4")
set(IMG4_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/img4/main.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/img4/randombytes.c"
)

add_custom_command(
    OUTPUT "${IMG4_TOOL}"
    COMMAND "${HOST_CC}"
            -Iinclude
            "-I${CMAKE_CURRENT_SOURCE_DIR}/lib/libimg4pq/include/public"
            "-I${MLDSA_DIR}"
            "-I${EMEX64_TOOLCHAIN}/EmexToolchain/include/public"
            -DMLD_CONFIG_PARAMETER_SET=87
            -O2 -Wall ${IMG4_CFLAGS}
            -o "${IMG4_TOOL}" ${IMG4_SOURCES} --std=c23
            "${HOST_LIBIMG4PQ_A}" "${HOST_MLDSA87_A}"
            ${IMG4_LIBS}
    DEPENDS ${IMG4_SOURCES} ${PROJECT_HEADERS} ${IMG4_TOOL_HEADERS}
            "${HOST_LIBIMG4PQ_A}" "${HOST_MLDSA87_A}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Building host tool ${IMG4_TOOL}"
    VERBATIM
)

set(LOGO_TOOL "${TOOLS_DIR}/logo")
add_custom_command(
    OUTPUT "${LOGO_TOOL}"
    COMMAND "${HOST_CC}" -Iinclude -O2 -Wall -lz -o "${LOGO_TOOL}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/logo/main.c"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/logo/main.c" "${CMAKE_CURRENT_SOURCE_DIR}/include/logo.h"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Building host tool ${LOGO_TOOL}"
    VERBATIM
)

if(EBOOT_TOOLS_ONLY)
    add_custom_target(img4 ALL DEPENDS "${IMG4_TOOL}")
    add_custom_target(host_tools DEPENDS "${IMG4_TOOL}" "${LOGO_TOOL}")
    return()
endif()

add_custom_target(img4 DEPENDS "${IMG4_TOOL}")
add_custom_target(host_tools DEPENDS "${IMG4_TOOL}" "${LOGO_TOOL}")

# Versioning
set(VERSION_HEADER "${GEN_INCLUDE_DIR}/build_version.h")
set(BUILD_COUNTER  "${CMAKE_BINARY_DIR}/.build_counter")

set(FIRMWARE_VERSION_INPUTS
    src/boot.S
    src/banner.c
    src/io/blk.c
    src/io/disk.c
    src/io/udc.c
    src/io/usb.c
    src/io/usbms.c
    src/io/pcie.c
    src/io/uart.c
    src/io/sata.c
    src/io/nvme.c
    src/fs/fat.c
    src/fs/ext4.c
    src/fs/universal.c
    src/display.c
    src/exc.c
    src/fwlib.c
    src/gui.c
    src/interrupt.c
    src/iso_font.c
    src/main.c
    src/nvram.c
    src/loader/elfreloc.c
    src/platform.c
    ld/securerom.ld
    ld/eboot.ld
    ld/llb.ld
    ${PROJECT_HEADERS}
    ${LIBIMG4PQ_FILES}
)

add_custom_command(
    OUTPUT "${VERSION_HEADER}"
    COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_version.sh" "${VERSION_HEADER}" "${BUILD_COUNTER}" "${BUILD_STYLE}"
    DEPENDS ${FIRMWARE_VERSION_INPUTS}
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Generating ${VERSION_HEADER}"
    VERBATIM
)

add_custom_target(version_header DEPENDS "${VERSION_HEADER}")

set(SIGNING_KEY "${IMG4_KEYS}/signing.key")
set(ROOT_KEY    "${IMG4_KEYS}/root.key")
set(KEYS_STAMP  "${CMAKE_BINARY_DIR}/.img4_keys.stamp")

add_custom_command(
    OUTPUT "${KEYS_STAMP}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${IMG4_KEYS}"
    COMMAND sh -c "if [ ! -f \"${ROOT_KEY}\" ] && [ ! -f \"${SIGNING_KEY}\" ]; then \"${IMG4_TOOL}\" init \"${IMG4_KEYS}\"; fi"
    COMMAND "${CMAKE_COMMAND}" -E touch "${KEYS_STAMP}"
    DEPENDS host_tools
    COMMENT "Checking codesigning keys in ${IMG4_KEYS}"
    VERBATIM
)

set(IMG4_ROOT_HEADER "${GEN_INCLUDE_DIR}/loader/img4_root.h")
add_custom_command(
    OUTPUT "${IMG4_ROOT_HEADER}"
    COMMAND "${IMG4_TOOL}" rom "${IMG4_KEYS}" "${IMG4_ROOT_HEADER}"
    DEPENDS "${IMG4_TOOL}" "${KEYS_STAMP}"
    COMMENT "Exposing ${IMG4_ROOT_HEADER}"
    VERBATIM
)

set(ECID_FILE "${CMAKE_BINARY_DIR}/ecid")
add_custom_command(
    OUTPUT "${ECID_FILE}"
    COMMAND sh -c "printf '0x%02x%s\\n' \"\$(( 0x\$(od -An -N1 -tx1 /dev/urandom | tr -d ' \\n') & 0x7f ))\" \"\$(od -An -N7 -tx1 /dev/urandom | tr -d ' \\n')\" > \"${ECID_FILE}\""
    COMMENT "Generating test ECID"
    VERBATIM
)

# Common compile flags
set(EMEX64_BASE_CFLAGS
    --target=emex64-unknown-elf
    -march=la64-v25
    -O2
    -g0
    -Wall
    -msoft-float
    -ffreestanding
    -nostdlibinc
    --std=c23
)

set(EMEX64_PIE_CFLAGS
    ${EMEX64_BASE_CFLAGS}
    -fno-jump-tables
    -fpie
    -ffunction-sections
    -fdata-sections
    -include "${CMAKE_CURRENT_SOURCE_DIR}/include/hidden.h"
)

add_subdirectory(lib/libc)

set(LIBIMG4PQ_FREESTANDING   ON CACHE BOOL "" FORCE)
set(LIBIMG4PQ_VERIFY_ONLY    ON CACHE BOOL "" FORCE)
set(LIBIMG4PQ_LIBC_TARGET    "eBoot::libc" CACHE STRING "" FORCE)
set(LIBIMG4PQ_EXTRA_INCLUDES "${EMEX64_TOOLCHAIN}/EmexToolchain/include/public" CACHE STRING "" FORCE)
set(LIBIMG4PQ_EXTRA_CFLAGS
    --target=emex64-unknown-elf
    -march=la64-v25
    -msoft-float
    -nostdlibinc
    -fno-jump-tables
    -fpie
    CACHE STRING "" FORCE
)

add_subdirectory(lib/libimg4pq)

# SecureROM
set(SECUREROM_SOURCES
    src/boot.S
    src/banner.c
    src/io/blk.c
    src/io/disk.c
    src/io/pcie.c
    src/io/sata.c
    src/io/nvme.c
    src/io/uart.c
    src/io/usb.c
    src/io/usbms.c
    src/io/udc.c
    src/fs/fat.c
    src/fs/ext4.c
    src/fs/universal.c
    src/exc.c
    src/fwlib.c
    src/interrupt.c
    src/main.c
    src/nvram.c
    src/loader/root.c
    src/loader/loader.c
    src/platform.c
    "${IMG4_ROOT_HEADER}"
)

add_executable(securerom.elf ${SECUREROM_SOURCES})
add_dependencies(securerom.elf version_header)
set_target_properties(securerom.elf PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${ELF_DIR}"
    LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ld/securerom.ld"
)
target_include_directories(securerom.elf PRIVATE ${COMMON_INCLUDE_DIRS})
target_compile_definitions(securerom.elf PRIVATE __SecureROM__ ${STYLE_DEFINES})
target_compile_options(securerom.elf PRIVATE
    $<$<COMPILE_LANGUAGE:C>:${EMEX64_BASE_CFLAGS}>
    $<$<COMPILE_LANGUAGE:ASM>:--target=emex64-unknown-elf>
)
target_link_options(securerom.elf PRIVATE -T "${CMAKE_CURRENT_SOURCE_DIR}/ld/securerom.ld")
target_link_libraries(securerom.elf PRIVATE
    libimg4pq
    eBoot::libc
    "${EMEX64_RT_LIB}"
)

set(SECUREROM_IMG "${IMG4_DIR}/securerom.img")
add_custom_command(
    OUTPUT "${SECUREROM_IMG}"
    COMMAND "${EMEX64_OBJCOPY}" -O binary "$<TARGET_FILE:securerom.elf>" "${SECUREROM_IMG}"
    DEPENDS securerom.elf
    COMMENT "Creating ${SECUREROM_IMG}"
    VERBATIM
)

# LowLevelBootloader (LLB)
set(COMMON_BOOT_SOURCES
    src/boot.S
    src/banner.c
    src/io/blk.c
    src/io/disk.c
    src/io/pcie.c
    src/io/sata.c
    src/io/nvme.c
    src/io/uart.c
    src/io/udc.c
    src/io/usb.c
    src/io/usbms.c
    src/fs/fat.c
    src/fs/ext4.c
    src/fs/universal.c
    src/display.c
    src/exc.c
    src/nvram.c
    src/fwlib.c
    src/interrupt.c
    src/main.c
    src/iso_font.c
    src/gui.c
    src/dram.c
    src/loader/root.c
    src/loader/loader.c
    src/platform.c
    "${IMG4_ROOT_HEADER}"
)

add_executable(llb.elf ${COMMON_BOOT_SOURCES})
add_dependencies(llb.elf version_header)
set_target_properties(llb.elf PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${ELF_DIR}"
    LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ld/llb.ld"
)
target_include_directories(llb.elf PRIVATE ${COMMON_INCLUDE_DIRS})
target_compile_definitions(llb.elf PRIVATE __LLB__ ${STYLE_DEFINES})
target_compile_options(llb.elf PRIVATE ${EMEX64_PIE_CFLAGS})
target_link_options(llb.elf PRIVATE -pie -T "${CMAKE_CURRENT_SOURCE_DIR}/ld/llb.ld")
target_link_libraries(llb.elf PRIVATE
    libimg4pq
    eBoot::libc
    "${EMEX64_RT_LIB}"
)

img4_pack_elf(llb illb "LLB")

# eBSS
add_executable(ebss.elf ${COMMON_BOOT_SOURCES})
add_dependencies(ebss.elf version_header)
set_target_properties(ebss.elf PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${ELF_DIR}"
    LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ld/llb.ld"
)
target_include_directories(ebss.elf PRIVATE ${COMMON_INCLUDE_DIRS})
target_compile_definitions(ebss.elf PRIVATE __eBSS__ ${STYLE_DEFINES})
target_compile_options(ebss.elf PRIVATE ${EMEX64_PIE_CFLAGS})
target_link_options(ebss.elf PRIVATE -pie -T "${CMAKE_CURRENT_SOURCE_DIR}/ld/llb.ld")
target_link_libraries(ebss.elf PRIVATE
    libimg4pq
    eBoot::libc
    "${EMEX64_RT_LIB}"
)

img4_pack_elf(ebss ebss "eBSS")

# eBoot
add_executable(eboot.elf ${COMMON_BOOT_SOURCES} src/loader/elfreloc.c src/loader/loader.c src/nvram.c)
add_dependencies(eboot.elf version_header)
set_target_properties(eboot.elf PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${ELF_DIR}"
    LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ld/eboot.ld"
)
target_include_directories(eboot.elf PRIVATE ${COMMON_INCLUDE_DIRS})
target_compile_definitions(eboot.elf PRIVATE __eBoot__ ${STYLE_DEFINES})
target_compile_options(eboot.elf PRIVATE ${EMEX64_PIE_CFLAGS})
target_link_options(eboot.elf PRIVATE
    -pie
    --no-dynamic-linker
    --export-dynamic
    --gc-sections
    -T "${CMAKE_CURRENT_SOURCE_DIR}/ld/eboot.ld"
)
target_link_libraries(eboot.elf PRIVATE
    libimg4pq
    eBoot::libc
    "${EMEX64_RT_LIB}"
)

img4_pack_elf(eboot ebot "eBoot")

# eBEC
add_executable(ebec.elf ${COMMON_BOOT_SOURCES} src/loader/elfreloc.c src/io/udc.c src/nvram.c)
add_dependencies(ebec.elf version_header)
set_target_properties(ebec.elf PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${ELF_DIR}"
    LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ld/eboot.ld"
)
target_include_directories(ebec.elf PRIVATE ${COMMON_INCLUDE_DIRS})
target_compile_definitions(ebec.elf PRIVATE __eBEC__ ${STYLE_DEFINES})
target_compile_options(ebec.elf PRIVATE ${EMEX64_PIE_CFLAGS})
target_link_options(ebec.elf PRIVATE
    -pie
    --no-dynamic-linker
    --export-dynamic
    --gc-sections
    -T "${CMAKE_CURRENT_SOURCE_DIR}/ld/eboot.ld"
)
target_link_libraries(ebec.elf PRIVATE
    libimg4pq
    eBoot::libc
    "${EMEX64_RT_LIB}"
)

img4_pack_elf(ebec ebec "eBEC")

# Logo & Bootable GPT/ESP Disk Image
set(LOGO_BIN  "${BIN_DIR}/emexlogo.bin")
set(LOGO_IM4P "${IM4P_DIR}/emexlogo.im4p")
add_custom_command(
    OUTPUT "${LOGO_BIN}"
    COMMAND "${LOGO_TOOL}"
            "${LOGO_PNG}" "${LOGO_BIN}" "${LOGO_SIZE}"
    DEPENDS "${LOGO_PNG}" "${LOGO_TOOL}"
    VERBATIM
)

add_custom_command(
    OUTPUT "${LOGO_IM4P}"
    COMMAND "${IMG4_TOOL}" pack
            logo "logo" "${LOGO_BIN}" "${LOGO_IM4P}"
    DEPENDS "${LOGO_BIN}" "${IMG4_TOOL}"
    COMMENT "Packing ${LOGO_IM4P}"
    VERBATIM
)

# Manifest
img4_manifest(boot
    "${IM4P_DIR}/llb.im4p"
    "${IM4P_DIR}/eboot.im4p"
    "${IM4P_DIR}/emexlogo.im4p"
    ${EXTRA_BOOT_IM4P}
)

img4_manifest(restore
    "${IM4P_DIR}/ebss.im4p"
    "${IM4P_DIR}/ebec.im4p"
    ${EXTRA_RESTORE_IM4P}
)

img4_stitch(llb boot)
img4_stitch(eboot boot)
img4_stitch(emexlogo boot)
img4_stitch(ebss restore)
img4_stitch(ebec restore)

foreach(PAYLOAD IN LISTS EXTRA_BOOT_IM4P)
    get_filename_component(NAME "${PAYLOAD}" NAME_WE)
    set(OUTPUT "${CMAKE_CURRENT_SOURCE_DIR}/../Build/${NAME}.img4")

    add_custom_command(
        OUTPUT "${OUTPUT}"
        COMMAND sh -c
                "\"${IMG4_TOOL}\" --ecid $(cat \"${ECID_FILE}\") stitch \"${IMG4_KEYS}\" \"${PAYLOAD}\" \"${IM4M_DIR}/boot.im4m\" \"${OUTPUT}\""
        DEPENDS
            "${PAYLOAD}"
            "${IM4M_DIR}/boot.im4m"
            "${IMG4_TOOL}"
            "${ECID_FILE}"
            "${IMG4_KEYS}/root.der"
        COMMENT "Stitching ${OUTPUT}"
        VERBATIM
    )
endforeach()

set(LLB_IMG4   "${IMG4_DIR}/llb.img4")
set(EBOOT_IMG4 "${IMG4_DIR}/eboot.img4")
set(EBSS_IMG4  "${IMG4_DIR}/ebss.img4")
set(EBEC_IMG4  "${IMG4_DIR}/ebec.img4")
set(LOGO_IMG4  "${IMG4_DIR}/emexlogo.img4")

set(BOOT_DISK_FILES "${LLB_IMG4}" "${EBOOT_IMG4}" "${LOGO_IMG4}")
set(ALL_DISK_FILES  ${BOOT_DISK_FILES} ${EXTRA_DISK_FILES})

set(DISK_IMG        "${CMAKE_BINARY_DIR}/disk.img")
set(BOOT_IMG        "${CMAKE_BINARY_DIR}/boot.img")
set(BOOT_ROOT       "${CMAKE_BINARY_DIR}/bootroot")

find_program(MKE2FS NAMES mke2fs
    HINTS
        /opt/homebrew/opt/e2fsprogs/sbin
        /usr/local/opt/e2fsprogs/sbin
    REQUIRED
)

find_program(SGDISK NAMES sgdisk REQUIRED)

add_custom_command(
    OUTPUT "${DISK_IMG}"

    COMMAND "${CMAKE_COMMAND}" -E rm -f "${DISK_IMG}" "${BOOT_IMG}"
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${BOOT_ROOT}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${BOOT_ROOT}"
    COMMAND "${CMAKE_COMMAND}" -E copy ${ALL_DISK_FILES} "${BOOT_ROOT}/"

    COMMAND dd if=/dev/zero "of=${BOOT_IMG}" bs=1048576 count=64
    COMMAND "${MKE2FS}" -t ext4 -F -q
            -b 4096
            -I 256
            -m 0
            -O none,extent,filetype,64bit,sparse_super,large_file
            -L BOOTROM
            -d "${BOOT_ROOT}"
            "${BOOT_IMG}"

    COMMAND dd if=/dev/zero "of=${DISK_IMG}" bs=1048576 count=66
    COMMAND "${SGDISK}"
            -n 1:2048:+64M
            -t 1:8300
            -c 1:BOOTROM
            "${DISK_IMG}"

    COMMAND dd "if=${BOOT_IMG}" "of=${DISK_IMG}"
            bs=1048576 seek=1 conv=notrunc

    COMMAND "${CMAKE_COMMAND}" -E rm -f "${BOOT_IMG}"
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${BOOT_ROOT}"

    DEPENDS ${ALL_DISK_FILES}
    COMMENT "Building GPT/ext4 image ${DISK_IMG}"
    VERBATIM
)

add_custom_target(firmware ALL
    DEPENDS "${SECUREROM_IMG}" "${EBSS_IMG4}" "${EBEC_IMG4}" "${DISK_IMG}"
)

# Firebloom inspired compiler hardening 🔥🌸
option(EBOOT_FIREBLOOM "Enable strict firmware compiler diagnostics" ON)

set(FIREBLOOM_CFLAGS
    -Wall
    -Wextra
    -Werror
    -Wconversion
    -Wsign-conversion
    -Wdouble-promotion
    -Wswitch-enum
    -Wimplicit-fallthrough
    -Wuninitialized
    -Wsometimes-uninitialized
    -Wconditional-uninitialized
    -Wnull-dereference
    -Warray-bounds
    -Wpointer-arith
    -Wcast-align
    -Wcast-qual
    -Wwrite-strings
    -Wstrict-prototypes
    -Wmissing-prototypes
    -Wmissing-declarations
    -Wshadow
    -Wundef
    -Wcomma
    -Widiomatic-parentheses
    -Wformat=2
    -Wformat-security
    -Wvla
)

if(EBOOT_FIREBLOOM)
    foreach(TARGET IN ITEMS
        securerom.elf
        llb.elf
        ebss.elf
        eboot.elf
        ebec.elf
    )
        target_compile_options(${TARGET} PRIVATE
            "$<$<COMPILE_LANGUAGE:C>:${FIREBLOOM_CFLAGS}>"
        )

        target_compile_definitions(${TARGET} PRIVATE
            EBOOT_FIREBLOOM=1
        )
    endforeach()

    message(STATUS "🔥🌸 Firebloom enabled")
endif()
