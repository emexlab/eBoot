# cmake/arch/emex64.cmake
set(EMEX64_TOOLCHAIN "${CMAKE_CURRENT_LIST_DIR}/../EmexToolchain" CACHE PATH "Path to EmexToolchain root")
set(EMEX64_LLVM      "${EMEX64_TOOLCHAIN}/llvm/install/bin")

set(ARCH_SYSTEM_PROCESSOR "emex64")
set(ARCH_CC               "${EMEX64_LLVM}/clang")
set(ARCH_LD               "${EMEX64_LLVM}/ld.lld")
set(ARCH_OBJCOPY          "${EMEX64_LLVM}/llvm-objcopy")
set(ARCH_RT_LIB           "${EMEX64_TOOLCHAIN}/llvm/install/lib/emex64/libclang_rt.builtins-softfp.a")

set(ARCH_EXTRA_INCLUDES
    "${EMEX64_TOOLCHAIN}/EmexToolchain/include/public"
    "${CMAKE_CURRENT_LIST_DIR}/include"
)

set(ARCH_BASE_CFLAGS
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

set(ARCH_PIE_CFLAGS
    ${ARCH_BASE_CFLAGS}
    -fno-jump-tables
    -fpie
    -ffunction-sections
    -fdata-sections
    -include "${CMAKE_CURRENT_SOURCE_DIR}/include/hidden.h"
)

set(ARCH_ASM_FLAGS
    --target=emex64-unknown-elf
)

set(ARCH_LIBIMG4PQ_CFLAGS
    --target=emex64-unknown-elf
    -march=la64-v25
    -msoft-float
    -nostdlibinc
    -fno-jump-tables
    -fpie
)

set(ARCH_SECUREROM_LD "${CMAKE_CURRENT_LIST_DIR}/ld/securerom.ld")
set(ARCH_EBOOT_LD     "${CMAKE_CURRENT_LIST_DIR}/ld/eboot.ld")

set(ARCH_BOOT_ASM     "${CMAKE_CURRENT_LIST_DIR}/src/boot.S")

set(ARCH_SECUREROM_SOURCES
    "${ARCH_BOOT_ASM}"
    "${CMAKE_CURRENT_LIST_DIR}/src/libc/rand.c"
)

set(ARCH_BOOT_SOURCES
    "${ARCH_BOOT_ASM}"
    "${CMAKE_CURRENT_LIST_DIR}/src/libc/rand.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/libc/reboot.c"
)

if(EBOOT_MK_EXPERIMENTAL)
    list(APPEND ARCH_BOOT_SOURCES
        "${CMAKE_CURRENT_LIST_DIR}/src/mk/mm/pm.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/mk/mm/pmap.c"
        "${CMAKE_CURRENT_LIST_DIR}/src/mk/vm/vm.c"
    )
endif()
