cmake_minimum_required(VERSION 3.22)

file(GLOB_RECURSE LIBC_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/string/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/stdio/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/stdlib/*.c"
)

add_library(eboot_libc STATIC)

target_sources(eboot_libc PRIVATE
    ${LIBC_SOURCES}
)

target_include_directories(eboot_libc PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_compile_options(eboot_libc PRIVATE
    -ffreestanding
    -fno-builtin
    -fno-stack-protector
    -fno-common
    -ffunction-sections
    -fdata-sections
    -Wall
    -Wextra
    -Os
)

set_target_properties(eboot_libc PROPERTIES
    OUTPUT_NAME "c"
    C_STANDARD 23
    C_STANDARD_REQUIRED ON
    C_VISIBILITY_PRESET default
    POSITION_INDEPENDENT_CODE ON
)

add_library(eBoot::libc ALIAS eboot_libc)
