# eBoot

## Introduction
eBoot is a bootloader inspired by Apple's iBoot using the same images and conventions iBoot does, just that this is completely open source and accessible and transparent unlike iBoot. eBoot is specifically made to run on emex64 as of now, since this is the CPU architecture we obviously are pushing, because we made that one.

eBoot initially was based on emexFirmware and SecureROM's source was separate from eBoot's and now SecureROM's source and eBoot's source are the same source(So just like Apple's SecureROM, ours is a stripped down version of eBoot instead of a stripped down version of iBoot). eBoot surpassed emexFirmware obviously. Originally emexFirmware was written in emex64 assembly entirely, later it was rewritten in C and now it is the precessor of eBoot, some of eBoot's code is still the same as in emexFirmware. If you see some API duplication's that is because some SecureROM source is not yet the same with one convention of eBoot.

## ToDo
- [ ] Add paging in eBoot to prevent memory being written out of areas allocated or preowned
- [ ] Add guard pages on stack memory
- [ ] Add a API to boot into the next IMG4 stage, not just for SecureROM
- [x] Copy to boot header into data section of the eBoot stage before initializing heap
- [ ] Rewrite heap allocator
- [ ] Switch to newer trap model
- [ ] Add privelege levels
- [ ] Add syscalling
- [ ] Create a device tree `e642500.dts` and add `devicetree.img4`
- [ ] Enable PAC in eBoot
- [ ] Rewrite libimg4pq to use heap memory and make it a clean API like apples Security.framework
