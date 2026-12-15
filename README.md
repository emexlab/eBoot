# eBoot

## Introduction
eBoot is a bootloader inspired by Apple's iBoot using the same images and conventions iBoot does, just that this is completely open source and accessible and transparent unlike iBoot. eBoot is specifically made to run on emex64 as of now, since this is the CPU architecture we obviously are pushing, because we made that one.

eBoot initially was based on emexFirmware and SecureROM's source was separate from eBoot's and now SecureROM's source and eBoot's source are the same source(So just like Apple's SecureROM, ours is a stripped down version of eBoot instead of a stripped down version of iBoot). eBoot surpassed emexFirmware obviously. Originally emexFirmware was written in emex64 assembly entirely, later it was rewritten in C and now it is the precessor of eBoot, some of eBoot's code is still the same as in emexFirmware. If you see some API duplication's that is because some SecureROM source is not yet the same with one convention of eBoot.

## ToDo
- [x] heap allocation API in eBoot's libc
- [x] finish `LLBF` MMIO mapping in [EmexToolchain](https://github.com/emexlab/emex64) so LLB can be loaded without SecureROM having to have a full set of drivers and second of all to make LLB only replaceable in OTA and in DFU restore mode.
- [x] add the eBoot boot header inside irecovery shell mode (yk apple's "modt" thingy)
- [x] fix KASLR
- [ ] add DFU mode on holding CMD + D
- [ ] add Recovery mode on holding CMD + R into installed eBoot Recovery

### SecureROM (Stage 1) (truely read-only through Mask ROM)
- [x] Asymetric code signing + validation without OpenSSL
- [x] FAT/EXT4 driver for disks. (for early development)
- [x] img4 loader and verifier
- [x] load a cryptographically signed file called `/llb.img4` into SRAM
- [x] execute LLB

### LLB (Stage 2)
- [x] Bring DRAM alive
- [x] load a cryptographically signed file called `/eboot.img4` into DRAM
- [x] execute eBoot

### eBoot (Stage 3)
- [x] Bring a logo to life by loading a cryptographically signed file called `/logo.img4`
- [ ] ~~Load cryptographically signed `/sptm.img4`~~ (needs SPTM extension implemented in LA64)
- [ ] Load cryptographically signed `/trustcache.img4`
- [x] Bring the kernel to life by loading a cryptographically signed file called `/kernelcache.img4`
- [x] execute kernelcache entry

## DFU Restore
DFU is not as hard through apple utillities, you simply need to download everything over USB it usually needs to boot and each stage verifies again. The thing is similar to apples model `eBSS` is `LLB` and `eBEC` is a advanced `eBoot`. `eBSS` stands for "eBoot Single Stage" and `eBEC` for "eBoot Epoch Change".

- [x] SecureROM waits on USB DFU host over UDC
- [x] SecureROM goes into download mode and downloads `eBSS.img4` into SRAM
- [x] SecureROM validates if `eBSS` is signed and if so detaches DFU and jumps to `eBSS`
- [x] `eBSS` trains DRAM and brings it alive
- [x] `eBSS` goes back into download mode and waits on `eBEC.img4` and downloads it into DRAM
- [x] `eBSS` validates if `eBEC` is signed and if so detaches from download mode and jumps to `eBEC`
- [x] `eBEC` is waiting on commands for restore
- [x] `eBEC` can receive img4 payloads
- [x] `eBEC` can be instructed to display a logo
- [x] `eBEC` can be instructed to boot into a kernelcache
