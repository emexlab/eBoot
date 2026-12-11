cmake_minimum_required(VERSION 3.22)
project(libimg4pq LANGUAGES C)

# Configuration knobs =3c
option(LIBIMG4PQ_FREESTANDING "Build for a freestanding bare-metal environment" OFF)
set(LIBIMG4PQ_LIBC_TARGET "" CACHE STRING "Optional C library target (e.g. eBoot::libc) for freestanding builds")

set(FREESTANDING_FLAGS
    -ffreestanding
    -fno-builtin
    -fno-stack-protector
    -fno-common
)

set(COMMON_WARN_OPT_FLAGS
    -ffunction-sections
    -fdata-sections
    -Wall
    -Wextra
)

# post quantum crypto shit
set(MLDSA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../mldsa/mldsa")

add_library(mldsa87 STATIC
    "${MLDSA_DIR}/mldsa_native.c"
)

target_include_directories(mldsa87 PUBLIC
    "${MLDSA_DIR}"
)

target_compile_definitions(mldsa87 PUBLIC
    MLD_CONFIG_PARAMETER_SET=87
    MLD_CONFIG_NO_KEYPAIR_API
    MLD_CONFIG_NO_SIGN_API
    MLD_CONFIG_REDUCE_RAM
)

target_compile_options(mldsa87 PRIVATE
    ${COMMON_WARN_OPT_FLAGS}
    $<$<NOT:$<CONFIG:Debug>>:-O3>
    $<$<BOOL:${LIBIMG4PQ_FREESTANDING}>:${FREESTANDING_FLAGS}>
)

set_target_properties(mldsa87 PROPERTIES
    C_STANDARD 23
    C_STANDARD_REQUIRED ON
    POSITION_INDEPENDENT_CODE ON
)

if(LIBIMG4PQ_LIBC_TARGET)
    target_link_libraries(mldsa87 PUBLIC "${LIBIMG4PQ_LIBC_TARGET}")
endif()

# the actual standalone post quantum img4 library

set(LIBIMG4PQ_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/crypto/shake256.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/der.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/img4.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/x509.c"
)

add_library(libimg4pq STATIC
    ${LIBIMG4PQ_SOURCES}
)

target_include_directories(libimg4pq
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include/public"
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/include/private"
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_compile_options(libimg4pq PRIVATE
    ${COMMON_WARN_OPT_FLAGS}
    $<$<NOT:$<CONFIG:Debug>>:-Os>
    $<$<BOOL:${LIBIMG4PQ_FREESTANDING}>:${FREESTANDING_FLAGS}>
)

target_link_libraries(libimg4pq PUBLIC
    mldsa87
)

set_target_properties(libimg4pq PROPERTIES
    C_STANDARD 23
    C_STANDARD_REQUIRED ON
    C_VISIBILITY_PRESET default
    POSITION_INDEPENDENT_CODE ON
)
