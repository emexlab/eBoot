# eBoot Makefile

# Configuration
BUILD_STYLE ?= DEVELOPMENT
LOGO_PNG ?= $(wildcard logo.png)
LOGO_SIZE ?= 128
IMG4_KEYS ?= $(HOME)/.emexlabs/img4

# Version stuff
VERSION_HEADER := Build/include/build_version.h
BUILD_COUNTER := Build/.build_counter

EBOOT_TAG = $(shell awk -F'"' '/define EBOOT_VERSION_STR/ {print "eBoot-" $$2}' $(VERSION_HEADER))

# Toolchain tools
EMEX64_LLVM := ../EmexToolchain/llvm/install/bin
EMEX64_CC := $(EMEX64_LLVM)/clang
EMEX64_LD := $(EMEX64_LLVM)/ld.lld
EMEX64_OBJCOPY = $(EMEX64_LLVM)/llvm-objcopy
CC := clang
LD := lld

# Defaults
CFLAGS_DEFAULT := -Iinclude -IBuild/include -I../EmexToolchain/EmexToolchain/include/public

# Sources
IMG4_SOURCES := tools/img4/main.c src/loader/img4.c src/loader/x509.c src/loader/der.c src/loader/monocypher.c src/loader/monocypher-ed25519.c

BOOT_DISK_FILES  := Build/img4/llb.img4 Build/img4/eboot.img4 Build/img4/emexlogo.img4
EXTRA_DISK_FILES ?=
DISK_FILES       := $(BOOT_DISK_FILES) $(EXTRA_DISK_FILES)

# Logging macros
LOG_STEP	= printf "\033[34m>>> %s\033[0m\n"
LOG_CMP		= printf "\033[34m * >>> %s\033[0m\n"
LOG_INFO	= printf "\033[90m** %s\033[0m\n"
LOG_ERR		= printf "\033[31m!! %s\033[0m\n"
LOG_OK		= printf "\033[32m++ %s\033[0m\n"

# In case I split the Makefile later on
export LOG_STEP LOG_CMP LOG_INFO LOG_ERR LOG_OK BUILD_STYLE LOGO_PNG LOGO_SIZE IMG4_KEYS VERSION_HEADER BUILD_COUNTER EMEX64_CC EMEX64_LD CC LD CFLAGS_DEFAULT

# Targets

all: Build/ecid Build/tools $(IMG4_KEYS)/signing.key Build/include/loader/img4_root.h Build/img4/securerom.img Build/img4/llb.img4 Build/img4/eboot.img4 Build/img4/emexlogo.img4 Build/disk.img

.PHONY: FORCE clean all
FORCE:

$(VERSION_HEADER): FORCE | Build
	@$(LOG_STEP) "generating $@"
	./tools/gen_version.sh "$@" "$(BUILD_COUNTER)" "$(BUILD_STYLE)"

EBOOT_TAG = $(if $(wildcard $(VERSION_HEADER)),$(shell awk -F'"' '/define EBOOT_VERSION_STR/ {print "eBoot-" $$2}' $(VERSION_HEADER)))

Build:
	mkdir -p Build/tools Build/include/loader Build/bin Build/img4 Build/obj Build/elf \
	Build/obj/securerom \
	Build/obj/llb \
	Build/obj/eboot

# Needed host tools
Build/tools/img4: $(IMG4_SOURCES) | Build
	@$(LOG_STEP) "building $@"
	$(CC) $(CFLAGS_DEFAULT) -O2 -Wall -o $@ $(IMG4_SOURCES)

Build/tools/logo: tools/logo/main.c include/logo.h | Build
	@$(LOG_STEP) "building $@"
	$(CC) $(CFLAGS_DEFAULT) -O2 -Wall -lz -o $@ tools/logo/main.c

Build/tools: Build Build/tools/img4 Build/tools/logo

# Code signing files
$(IMG4_KEYS)/signing.key: | Build/tools/img4
	@$(LOG_STEP) "creating codesigning key"
	mkdir -p "$(dir $(IMG4_KEYS))"
	Build/tools/img4 init "$(IMG4_KEYS)"

Build/include/loader/img4_root.h: Build/tools/img4 $(IMG4_KEYS)/signing.key | Build/include
	@$(LOG_STEP) "exposing $@ (so SecureROM can validate img4 files)"
	Build/tools/img4 rom "$(IMG4_KEYS)" $@

# ECID for testing VM

Build/ecid: | Build
	printf '0x%016x\n' "$$(( 0x$$(od -An -N8 -tx1 /dev/urandom | tr -d ' \n') & 0x7fffffffffffffff ))" > $@

# SecureROM (Stage 1 Bootloader)
Build/img4/securerom.img: SECUREROM_SOURCES := src/blk.c src/boot.c src/disk.c src/exc.c src/fat.c src/fwlib.c src/interrupt.c src/main.c src/nvram.c src/pcie.c src/printf.c src/put.c src/sata.c src/string.c src/uart.c src/usb.c src/usbms.c src/loader/der.c src/loader/img4.c src/loader/monocypher-ed25519.c src/loader/monocypher.c src/loader/x509.c
Build/img4/securerom.img: SECUREROM_OBJECTS := Build/obj/securerom/boot_asm.o $(addprefix Build/obj/securerom/,$(notdir $(SECUREROM_SOURCES:.c=.o)))
Build/img4/securerom.img: SECUREROM_CFLAGS := $(CFLAGS_DEFAULT) --target=emex64-unknown-elf -D__SecureROM__ -O2 -g0 -Wall -msoft-float -ffreestanding -nostdlibinc -MMD -MP
Build/img4/securerom.img: $(VERSION_HEADER)
	@$(LOG_STEP) "building $@"
	$(EMEX64_CC) --target=emex64-unknown-elf -o Build/obj/securerom/boot_asm.o -D__SecureROM__ -c asm/boot.S
	@set -e; for f in $(SECUREROM_SOURCES); do \
		echo "$(EMEX64_CC) $(SECUREROM_CFLAGS) -c $$f -o Build/obj/securerom/$$(basename $$f .c).o"; \
		$(EMEX64_CC) $(SECUREROM_CFLAGS) -c $$f -o Build/obj/securerom/$$(basename $$f .c).o; \
	done;
	$(EMEX64_LD) -T ld/securerom.ld $(SECUREROM_OBJECTS) $(EMEX64_LLVM)/../lib/emex64/libclang_rt.builtins-softfp.a -o Build/elf/securerom.elf
	$(EMEX64_OBJCOPY) -O binary Build/elf/securerom.elf $@

# LowLevelBootloader (Stage 2 Bootloader)
Build/img4/llb.img4: LLB_SOURCES := src/blk.c src/boot.c src/disk.c src/exc.c src/fat.c src/fwlib.c src/interrupt.c src/main.c src/nvram.c src/pcie.c src/printf.c src/put.c src/sata.c src/string.c src/uart.c src/usb.c src/usbms.c src/loader/der.c src/loader/img4.c src/loader/monocypher-ed25519.c src/loader/monocypher.c src/loader/x509.c src/iso_font.c src/gui.c
Build/img4/llb.img4: LLB_OBJECTS := $(addprefix Build/obj/llb/,$(notdir $(LLB_SOURCES:.c=.o)))
Build/img4/llb.img4: LLB_CFLAGS := $(CFLAGS_DEFAULT) --target=emex64-unknown-elf -D__LLB__ -O2 -g0 -Wall -msoft-float -ffreestanding -nostdlibinc -MMD -MP -fno-jump-tables -fpie -ffunction-sections -fdata-sections -include include/hidden.h
Build/img4/llb.img4: Build/img4/securerom.img
	@$(LOG_STEP) "building $@"
	@set -e; for f in $(LLB_SOURCES); do \
		echo "$(EMEX64_CC) $(LLB_CFLAGS) -c $$f -o Build/obj/llb/$$(basename $$f .c).o"; \
		$(EMEX64_CC) $(LLB_CFLAGS) -c $$f -o Build/obj/llb/$$(basename $$f .c).o; \
	done;
	$(EMEX64_LD) -pie -T ld/eboot.ld $(LLB_OBJECTS) $(EMEX64_LLVM)/../lib/emex64/libclang_rt.builtins-softfp.a -o Build/elf/llb.elf
	$(EMEX64_OBJCOPY) -O binary Build/elf/llb.elf Build/bin/llb.bin
	Build/tools/img4 --ecid $$(cat Build/ecid) sign "$(IMG4_KEYS)" illb "LLB" Build/bin/llb.bin $@

# eBoot (Stage 3 Bootloader)
Build/img4/eboot.img4: EBOOT_SOURCES := src/blk.c src/boot.c src/disk.c src/exc.c src/fat.c src/fwlib.c src/interrupt.c src/main.c src/nvram.c src/pcie.c src/printf.c src/put.c src/sata.c src/string.c src/uart.c src/usb.c src/usbms.c src/loader/der.c src/loader/img4.c src/loader/monocypher-ed25519.c src/loader/monocypher.c src/loader/x509.c src/iso_font.c src/gui.c src/elfreloc.c
Build/img4/eboot.img4: EBOOT_OBJECTS := $(addprefix Build/obj/eboot/,$(notdir $(EBOOT_SOURCES:.c=.o)))
Build/img4/eboot.img4: EBOOT_CFLAGS := $(CFLAGS_DEFAULT) --target=emex64-unknown-elf -D__eBoot__ -O2 -g0 -Wall -msoft-float -ffreestanding -nostdlibinc -MMD -MP -fno-jump-tables -fpie -ffunction-sections -fdata-sections -include include/hidden.h
Build/img4/eboot.img4: Build/img4/llb.img4
	@$(LOG_STEP) "building $@"
	@set -e; for f in $(EBOOT_SOURCES); do \
		echo "$(EMEX64_CC) $(EBOOT_CFLAGS) -c $$f -o Build/obj/eboot/$$(basename $$f .c).o"; \
		$(EMEX64_CC) $(EBOOT_CFLAGS) -c $$f -o Build/obj/eboot/$$(basename $$f .c).o; \
	done;
	$(EMEX64_LD) -pie --no-dynamic-linker --export-dynamic --gc-sections -T ld/eboot.ld $(EBOOT_OBJECTS) $(EMEX64_LLVM)/../lib/emex64/libclang_rt.builtins-softfp.a -o Build/elf/eboot.elf
	$(EMEX64_OBJCOPY) -O binary Build/elf/eboot.elf Build/bin/eboot.bin
	Build/tools/img4 --ecid $$(cat Build/ecid) sign "$(IMG4_KEYS)" ebot "eBoot" Build/bin/eboot.bin $@

# Logo
Build/img4/emexlogo.img4: $(LOGO_PNG) Build/tools/logo Build/tools/img4 Build/ecid
	Build/tools/logo $(LOGO_PNG) Build/bin/emexlogo.bin $(LOGO_SIZE)
	Build/tools/img4 --ecid $$(cat Build/ecid) sign "$(IMG4_KEYS)" logo "logo" Build/bin/emexlogo.bin $@

Build/disk.img: $(DISK_FILES)
	rm -f $@ Build/esp.img
	dd if=/dev/zero of=Build/esp.img bs=1048576 count=64 2>/dev/null
	mformat -i Build/esp.img -v BOOTROM ::
	mcopy -i Build/esp.img $(DISK_FILES) ::/
	dd if=/dev/zero of=$@ bs=1048576 count=66 2>/dev/null
	sgdisk -n 1:2048:+64M -t 1:EF00 -c 1:"EFI system partition" $@ >/dev/null
	dd if=Build/esp.img of=$@ bs=1048576 seek=1 conv=notrunc 2>/dev/null
	rm -f Build/esp.img

clean:
	rm -rf Build
