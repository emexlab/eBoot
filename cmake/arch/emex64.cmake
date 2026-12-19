# cmake/arch/emex64.cmake
set(EMEX64_TOOLCHAIN "${CMAKE_CURRENT_SOURCE_DIR}/../EmexToolchain" CACHE PATH "Path to EmexToolchain root")
set(EMEX64_LLVM      "${EMEX64_TOOLCHAIN}/llvm/install/bin")

set(ARCH_SYSTEM_PROCESSOR "emex64")
set(ARCH_CC               "${EMEX64_LLVM}/clang")
set(ARCH_LD               "${EMEX64_LLVM}/ld.lld")
set(ARCH_OBJCOPY          "${EMEX64_LLVM}/llvm-objcopy")
set(ARCH_RT_LIB           "${EMEX64_TOOLCHAIN}/llvm/install/lib/emex64/libclang_rt.builtins-softfp.a")

set(ARCH_EXTRA_INCLUDES
    "${EMEX64_TOOLCHAIN}/EmexToolchain/include/public"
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

set(ARCH_SECUREROM_LD "${CMAKE_CURRENT_SOURCE_DIR}/src/arch/emex64/ld/securerom.ld")
set(ARCH_EBOOT_LD     "${CMAKE_CURRENT_SOURCE_DIR}/src/arch/emex64/ld/eboot.ld")

set(ARCH_BOOT_ASM "src/arch/emex64/boot.S")

set(ARCH_SECUREROM_SOURCES
    "${ARCH_BOOT_ASM}"
    src/arch/emex64/rand.c
)

set(ARCH_BOOT_SOURCES
    "${ARCH_BOOT_ASM}"
    src/arch/emex64/reboot.c
    src/arch/emex64/rand.c
    src/arch/emex64/mm/pm.c
    src/arch/emex64/mm/pmap.c
    src/arch/emex64/vm/vm.c
)
