# Architecture

## Start sequence

```
tablet's own start-up software (XBL, ABL)
  └─ boot_a, or an image from `fastboot boot`
       ├─ with the start menu: dualboot/ ── Android's own kernel
       │                                └─ macOS, below
       └─ firmware/BootShim ── arms the safety timer, copies the UEFI
            └─ UEFI (Mu-Silicium, firmware/overlay)
                 └─ DarwinBoot: reads the payload (a FAT disk in memory), expands the kernel
                      └─ XNU with the drivers of package/ built in
                           ├─ mounts the system from the partition `unixnu`
                           ├─ unpacks the add-on to /private/var/ngpu on Data
                           └─ launchd ── WindowServer, desktop
```

macOS's own programs run unchanged. The kernel is built from Apple's open source, and Apple's closed kernel extensions come from the IPSW.

## Parts

| Part | Where | Job |
|---|---|---|
| Storage | ShengUfs (`feeds.toml`) + `patches/ufs` + `package/SourceStorage.cpp` | the UFS chip. Refuses to write outside its own windows |
| Data disk | UniXNU's `NativeRamBlock` + `patches/ramblock` | maps the Data volume to the partition, through a header and a page map |
| Display | GopFramebuffer + `patches/gopframebuffer` + `package/Display.cpp` | shows WindowServer's frames directly from memory, through the settings the start-up software left |
| Graphics, kernel half | UniXNU's Adreno740 + `package/gpu` | power, clocks, memory translation, submission |
| Graphics, program half | NativeMetal + `patches/nativemetal` + Mesa + `patches/unixnu/mesa-upper-bound.patch` | Metal and OpenCL: translates Apple's shader code to the Adreno's |
| Processor, interrupts, sleep | ArmCpu + `patches/submodules/ArmCpu.patch` + `package/power` | eight cores, clocks, sleep |
| Touch, pointer, light | `package/input` | the NT36523N touch chip, HID devices for macOS |
| Sound | `package/audio` (kernel) + `hal` (CoreAudio plug-in) | starts the audio DSP; speakers and microphones |
| Motion sensor | `package/audio/Tb321fuSensors.cpp`, `Tb321fuFastRpc.cpp` | lives on the same DSP |
| Wi-Fi and AirDrop | `drivers/Ath12kWifi` + `package/wifi` | the WCN7850 chip; `en0` and `awdl0` |
| Bluetooth | `package/bluetooth` | same chip, over a serial line. A shim answers the Apple and Broadcom commands the chip lacks |
| Video | `package/video` | the Iris decoder, offered to VideoToolbox as a virtual machine's decoder |
| USB | `patches/xnu-12377/tb321fu-usb-console.patch` + `package/usb` | one controller: a console towards a computer, or a host for accessories |
| Camera | `package/camera` + `apps/webcam` | the kernel only opens a door; a program drives the camera and plays a USB webcam, one process for each of the two |
| Battery, light, buttons | `package/power` | reads the battery through its processor (part of the audio DSP's firmware), and can pause charging: one setting, off by default. **Never send property 0x18**, see [safety.md](safety.md) |
| Password store | AppleKeyStoreState + `package/KeyStore.cpp` | a stand-in for the Secure Enclave |

## Two halves that must match

- **Kernel and add-on.** The graphics driver, the sound plug-in and helper programs are in the add-on, not in the kernel. A new one needs three things: the file in the add-on, its hash in the trust cache, and a new payload.
- **Kernel and its own drivers.** The drivers are compiled before the kernel, with structure offsets of the kernel before. After a change of kernel options, build twice.
- **OS build and tables.** `scripts/*-26C5035r.json`, `package/usb/Tb321fuXhciAbi.h` and `package/video/iris/kernel/Avd*` fit exactly one macOS build.

## Who has the last word

| Question | Answer |
|---|---|
| Which kernel arguments? | `board.toml` `[payload]`, plus `--kernel-arg`; everyday set `A7dpu` in `lab/args.sh` |
| Which settings turn on by themselves? | `tb321fu_usual_settings` in `package/power/Tb321fuExtras.c` |
| Which patches, in which order? | the `series` files; the rest in [patches.md](patches.md) |
| What must a good image contain? | `scripts/check-tb321fu-payload.py` |
