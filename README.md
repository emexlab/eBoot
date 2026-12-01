# ToDo

### SecureROM (Stage 1) (truely read-only through Mask ROM)
- [x] Asymetric code signing + validation without OpenSSL.
- [x] FAT driver for disks. (for early development)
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

### Kernel (Stage 4)
- [ ] Pointer Authentication Codes (PAC) setup
- [x] Interrupt Controller Management (ICM)
- [x] Physical Memory Management (PMM)
- [x] physical map (pmap) bootstrapping
- [ ] Virtual Memory Management (VMM)

## DFU Restore
DFU is not as hard through apple utiliteies, you simply need to download everything over USB it usually needs to boot and each stage verifies again. The thing is similar to apples model `eBSS` is `LLB` and `eBEC` is a advanced `eBoot`. `eBoot` stands for "eBoot Single Stage" and `eBEC` for "eBoot Epoch Change".

- [x] SecureROM waits on USB DFU host over UDC
- [x] SecureROM goes into download mode and downloads `eBSS.img4` into SRAM
- [x] SecureROM validates if `eBSS` is signed and if so detaches DFU and jumps to `eBSS`
- [x] `eBSS` trains DRAM and brings it alive
- [ ] `eBSS` goes back into download mode and waits on `eBEC.img4` and downloads it into DRAM
- [ ] `eBSS` validates if `eBEC` is signed and if so detaches from download mode and jumps to `eBEC`
- [ ] `eBEC` is waiting on commands for restore
