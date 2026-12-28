# Words used here

| Word | Meaning |
|---|---|
| **ABL** | the last part of the tablet's own start-up software. It loads the boot image. |
| **Add-on** | one packed file that the kernel gets at the start, with drivers, helper programs and firmware in it. |
| **AOP** | the always-on processor. It switches the memory and the main supplies off when nobody asks for them any more. |
| **AWDL** | the direct Wi-Fi link between two Apple devices that AirDrop uses. |
| **BCM, vote** | a request of one part of the chip for a bus or for the memory. "Nothing" lets it rest. |
| **Boot argument** | a word such as `awdl=0` that switches something in the kernel at the start. |
| **`boot_a`, slot a** | Android keeps two sets of start partitions, a and b. This port uses a. |
| **Bootloader, unlocked** | the start-up software; unlocked, it also starts systems that Lenovo did not sign. |
| **Chip id** | here: a random number you make once, from which macOS's keychain key comes. Keep it secret. |
| **Code hash, cdhash** | a program's fingerprint. macOS starts a program without Apple's signature only when it knows the hash. |
| **Deep sleep** | a sleep in which the memory rests too, not only the processor cores. |
| **DSP, ADSP** | a small extra processor in the chip for sound, sensors and the battery. |
| **EDL, 9008** | the chip's emergency mode. The screen is black. |
| **fastboot** | the tablet's screen, and the program on the computer, for loading and writing images. |
| **From memory** | started with `fastboot boot`: the image is loaded, not written. A restart ends it. |
| **GMU** | the graphics chip's own little controller for its clock and power. |
| **IPSW** | Apple's file with a whole system. |
| **kirby** | Lenovo's inner name for this tablet. |
| **LLCC** | the cache that all parts of the chip share, in front of the memory. |
| **Mesa, NativeMetal** | the open graphics compiler, and the driver that makes Apple's Metal run on top of it. |
| **Partition** | a named part of the storage. |
| **PSCI** | the call with which a processor core asks the firmware to switch it off. |
| **QDSS** | the chip's unit for debug traces. Its clock, left half on, kept the tablet from waking. |
| **RSC, TCS** | the mailbox for requests to the AOP, and its slots. Some are sent by the hardware itself at sleep and at wake. |
| **Safety timer, watchdog** | restarts the tablet when the system no longer answers. "Dead man" in the older texts. |
| **Stage** | one step of the port, from `1` (only the menu) to `7p` (the desktop). |
| **Sysctl** | a setting of the running kernel, read or changed in Terminal with `sysctl`. |
| **Trust cache** | the list of code hashes the kernel accepts. |
| **TWRP** | a recovery system with `adb` as root. |
| **UEFI** | the firmware that starts here between the tablet's own software and macOS's kernel. |
| **UniXNU** | the project that makes Apple's open kernel, XNU, run on other hardware. |
| **Y700, TB321FU** | the tablet: Lenovo Legion Tab Y700 Gen 3, sold in 2025. |
