# From zero to the known-good state

For an agent that rebuilds this port on a TB321FU, in an order that stops at the first fault. As of 2026-12-31, checked file by file against image `b8ed9ad1`. The one installed since, `0a8d2877`, has a newer kernel and newer graphics; its start arguments and parts were not compared with this guide again.
It gives the order, the expected lines and the reasons to stop; the details stay in the documents it links to. Read [safety.md](safety.md) first.

**What is known about which tablet**

| | |
|---|---|
| The daily system, both partition changes, the start menu | one tablet, 12 GB / 256 GB |
| Stages 1 to 7p, one after the other, in December 2026 | another TB321FU with a larger disk, by the first author. There macOS lay in `userdata` itself. Those records are in [PORT-REFERENCE.md](../PORT-REFERENCE.md#stages) and `porting.toml` |
| Stages 4 and 4-smp on the 256 GB tablet | done, logs kept |
| Stages 5a-hc to 6c on the 256 GB tablet | no log kept, so no claim |
| Any further tablet, any other size | never tried |

If you have the saved files, [identify the layout offline](../VARIANT.md) before choosing a build. If not, do it after the backup in [section 3](#3-from-memory-before-any-write).
`inventory-only` means Android still owns the space. `stop-existing` means there is a `unixnu` partition already: keep it, and ask the owner before any further step that writes.
After section 4, with the block numbers given there, this is the expected answer; other sizes give `stop`. If the check fails, stop.
Every result leaves `install_allowed` false. A match on 16 GB / 512 GB does not validate the 12 GB / 256 GB build or the block numbers in [section 4](#4-partitions).

**Marks:** 🟢 writes nothing to the tablet. 🟡 writes only to macOS's own partitions. 🔴 erases something or changes how the tablet starts: needs the owner's yes, each time.

What nobody can give you: start images, firmware, Apple's files, the camera's settings, a chip id. You make or extract each one yourself.

- [1. Sources and tools](#1-sources-and-tools)
- [2. Build](#2-build)
- [3. From memory, before any write](#3-from-memory-before-any-write)
- [4. Partitions](#4-partitions)
- [5. macOS from the storage](#5-macos-from-the-storage)
- [6. The everyday image](#6-the-everyday-image)
- [7. Ways back](#7-ways-back)
- [Who owns the SMMU at the start](#who-owns-the-smmu-at-the-start)
- [Packed 64-bit fields and alignment (MHI)](#packed-64-bit-fields-and-alignment-mhi)
- [Open gaps](#open-gaps)

## 1. Sources and tools

🟢 All of this happens on the computer.

### 1.1 The firmware source

`uefi-sheng` at `66421cb7bb5694843aec8de1ca3d1de4c20cca38` **is public** (checked without an account on 2026-12-31; BSD-2-Clause). It lies on the branch
`sheng`, but no branch or tag ends there. A shallow clone does not contain it, and `git clone --branch` does not take a commit. Fetch it by its number:

```sh
git init uefi-sheng && cd uefi-sheng
git remote add origin https://github.com/UniXNU/uefi-sheng.git
git fetch --depth 1 origin 66421cb7bb5694843aec8de1ca3d1de4c20cca38
git checkout FETCH_HEAD
```

- **Expect:** `git rev-parse HEAD` prints the same number.
- **Stop if** it does not. Do not take the newest `sheng` instead: we never built with it.

We change nothing in it by hand. `scripts/build-tb321fu-firmware.py` adds `firmware/overlay` and applies the two patches in `firmware/patches` to a copy of DarwinBoot.

### 1.2 The other sources

The commits are in [`upstream.toml`](../../upstream.toml), [`feeds.toml`](../../feeds.toml) and [`unixnu.lock`](../../unixnu.lock). On 2026-12-31 every one could be
read without an account.

The SoC repository `sm8650` first came from `loolooc/UniXNU-sm8650-common`, which is gone (404). `feeds.toml` now names
[Asultop/UniXNU-sm8650-common](https://github.com/Asultop/UniXNU-sm8650-common), licence BSD-2-Clause-Patent. It has the same commit, `0ecf7ae0e65eae5f1771edf2c94d93b09b3cf0ef`,
with the same tree as our copy (`50d1433bbf381ae1b5ee123cce75580642ed1805`). If you have an older clone of this repository, pull first.

- **Expect:** `./unixnu fetch -D ../device --os macos-27.3-26C5035r` ends without an error.
- **Stop if** a commit cannot be found. Do not replace it by a newer one.
- We tried the new address with `git fetch` of that commit, not with a whole `unixnu fetch` from nothing.

### 1.3 Patches by hand

UniXNU's build applies only a part of our patches. The commands for the rest, in order, are in [patches.md](patches.md#where-each-folder-goes). Two are easily missed:
`AppleKeyStoreState` goes to `2051df32`, newer than UniXNU's own pin, and `patches/nativemetal` goes into NativeMetal before the graphics driver is built.

- **Stop if** `git apply` refuses a file. The base is then another commit.

### 1.4 Tools

| Tool | On our Mac, 2026-12-31 | In `.github/workflows` |
|---|---|---|
| macOS | 27.2.1 | the runner `macos-26` |
| Xcode | 27.3 (27C47) | 26.6 |
| macOS SDK | 27.3 (26C57) | that of Xcode 26.6 |
| clang, lld, llvm-objcopy (Homebrew) | 22.1.8 | Homebrew's newest |
| Rust | 1.98.0 with `rust-src` | the same |
| Python | 3.15.2; edk2-pytool-extensions 0.31.7, edk2-pytool-library 0.23.18 | see the workflow |
| dtc, CMake, Ninja, xz | 1.8.1, 4.5.2, 1.13.2, 5.8.5 | Homebrew's newest |

These are the versions installed today. The build does not record its Xcode, so that each part of the image was made with exactly these is likely, not proven.

### 1.5 Files from the tablet

[INSTALL.md, section 3](../INSTALL.md#3-take-the-files-from-your-own-tablet). `proprietary-files.txt` names each file and its place; [addon.md](addon.md#1-read-your-tablets-partitions) has the commands that read them.
The .136 recipe takes Wi-Fi from linux-firmware. [CN .184](addon.md#cn-184-prc-inputs) takes the whole PRC set from the tablet.

## 2. Build

🟢 Commands: [build-and-test.md](build-and-test.md#build) and [PORT-REFERENCE.md](../PORT-REFERENCE.md#build). What must come out, in the order of the start:

| Part | Made by | Expect |
|---|---|---|
| Firmware `SILICIUM_UEFI.fd` | `scripts/build-tb321fu-firmware.py` | 3,145,728 bytes; `check-tb321fu-firmware.py` and `check-tb321fu-fv.py` pass |
| Kernel | `lab/kernel.sh` | `kernel ok ... check PASS` |
| System image, empty Data volume, trust cache | the steps in `userdata.yml` and `package.yml` | their check scripts pass |
| Payload: prepared kernel, Data volume, trust cache, add-on | `lab/stage.sh`, `lab/pack-metal.sh` | `check-tb321fu-payload.py --stage` passes |
| Start image: `BootShim` and firmware as the "kernel", payload as the "ramdisk", the stock `006.dtb` with one node added | `scripts/build-tb321fu-bootimg.py` | `stage N READY`; [layout](../PORT-REFERENCE.md#boot-image) |

- **Stop if** any check fails. Never go around one.
- Our firmware has the sha256 `265a63e58bd311d71b732465df185ca8d9ba7f0a951c2f234df7d97575c3bca1`. Another sum is **no** fault by itself: we do not know whether the build gives the same bytes on another computer.
- The start image can never have our sum: it holds your own chip id.
- **The package workflow does not build our kernel.** It leaves out patches, among them sleep, and its trust cache step stops at present ([state.md](state.md)). Use it as a description of the steps.

## 3. From memory, before any write

Needs an unlocked bootloader. 🔴 **Unlocking erases Android.** Then [back up](../INSTALL.md#1-back-up-first), and compare the sums of the copies with the tablet's.

Each step is `lab/run.sh STAGE`. It checks the image's sum and that the tablet says `kirby`, sends the image with `fastboot boot`, records the console and waits for fastboot.
**All stages here are 🟢.** Do one at a time and go on only when it did what the table says.

| Stage | Expect | Stop if |
|---|---|---|
| `1` | the firmware's menu on the panel, then fastboot by itself | the tablet does not come back: see [7](#7-ways-back) |
| `2`, `3` | the kernel's coloured bars; fastboot again after `autoreset` and up to about 45 s | `DARWINBOOT: boot refused`; the line below names the check |
| `4` | a USB device `1209:0001`, serial name `TB321FUXNU1`; `tb321fu usb: armed`, `connected at high speed`, `configured by the host`; `tb321fu watchdog: taken over`. With `autoreset=180` back in fastboot after about 222 s | no console, or it ends before the deadline |
| `4-smp` | the same, and all eight cores in the lines `tb321fu cpus:` | a core is missing |
| `4b` | the same with slot a active | any difference |

**The early USB console** is stage 4. It starts with the kernel's first line and shows nothing of the firmware. It works this early only after `fastboot boot`, because the
bootloader then leaves USB running. After a start from the tablet's own storage it is refused (`the controller soft reset did not finish`) and comes later, with the USB driver.
For the time before that, read `kern.tb321fu_prev_log` in the next session, or use `lab/crashlog.sh` from TWRP.

Then three stages that read the storage and write nothing. **They end in a panic on purpose:** the panic text is the result.

| Stage | Expect in the panic | Stop if |
|---|---|---|
| `5a-hc` | the state of the UFS host: power and clocks on, `HCE 1`, both doorbells 0 | the bus is refused |
| `5a-smmu` | `NATIVE_UFS smmu plan`, `groups=107 banks=71`, `error=none`, and a plan with a free group and bank | `error=` anything else. Read [Who owns the SMMU](#who-owns-the-smmu-at-the-start) before the next stage |
| `5a` | first and last block of the partition named `unixnu`; `manifest status 1` before the system image is written | not exactly the numbers of your own partition table |

`5a` looks for a partition named `unixnu` (`patches/ufs/0005`), so it belongs **after** the first partition change in section 4. The two others can run before it.

> A start from memory is not always free of writes. From stage `6b` on, and with the everyday image, macOS writes its log and its Data, however the image was started.

## 4. Partitions

Disk `sda`, blocks of 4096 bytes. **Example of the 256 GB model; compute your own from your own table.**

| State | `userdata` (Android) | `unixnu_ext` | `unixnu` |
|---|---|---|---|
| As delivered | 3613096..60884986, 234.6 GB | none | none |
| After the first change | 3613096..34670335, 127.2 GB | none | 34670336..60884986, 107.4 GB |
| Today | 3613096..23144447, 80.0 GB | 23144448..34670335, 47.2 GB | unchanged |

Inside `unixnu`, from the front: a manifest, the three system images with their hash tables, macOS's Data store, and in the last 32 MiB the log. `unixnu_ext` holds only more
of the Data store. The second change is optional, and nothing after it needs it. How the Data store grows: [STORAGE.md](../STORAGE.md).

| Step | Command | Writes | Expect | Stop if |
|---|---|---|---|---|
| 4.1 Make the new table | `lab/split.py` shows how for the second change. It needs [gpt_split.py](https://github.com/CharlesGool/tb321fu-android-armada-dualboot/blob/HEAD/tools/gpt_split.py). The first has no published script | 🟢 files on the computer | only the last block of `userdata` changes, and one entry is new | two entries overlap, or anything else differs |
| 4.2 Look | `lab/repartition.py check`, in TWRP | 🟢 | the tablet's table equals your dump; nothing is mounted | any difference |
| 4.3 Write | `lab/repartition.py write` | 🔴 **the partition table; Android's data is lost** | read back and equal | it reports that it put the old table back |
| 4.4 Android once | start it, switch USB debugging on again | Android sets itself up | Android starts | it does not: put the old table back, [7](#7-ways-back) |

`repartition.py`, `split.py` and `write-root.sh` hold the numbers and sums of one tablet and stop on any other. That is wanted. Change a number only when you have read it from your own tablet.

## 5. macOS from the storage

| Step | Writes | Expect | Stop if |
|---|---|---|---|
| 5.1 `5a` from section 3 | 🟢 | the borders of `unixnu` | other numbers |
| 5.2 `lab/write-root.sh`, in TWRP | 🔴 overwrites the front of `unixnu` | `macOS copy VERIFIED` | `copy differs` |
| 5.3 `5c` | 🟢 | `manifest status 0`; three windows and three objects with the names, places, sizes and first hash bytes of your `userdata-root.json` | one differs |
| 5.4 `6a` | 🟢 the system is read only, Data is in memory | the lines below, up to launchd | `Waiting on` the root |
| 5.5 `6b` | 🟡 the log window | as `6a`, and the log can be read in TWRP | the log lies anywhere but in the last 32 MiB of `unixnu` |
| 5.6 `6c-first` | 🔴 **makes macOS's Data empty** | Data is mounted, launchd runs | `persistent store state N` |
| 5.7 `6c` | 🟡 Data | Data is mounted again **without** being emptied | the same |
| 5.8 `7c-first` … `7p` | each `-first` 🔴 empties Data, the others 🟡 | [the table of stages](../PORT-REFERENCE.md#stages) | the first one that does less than the table says |

**Where root and Data are opened.** Times are seconds in the kernel's log, from a good start of the everyday system on 2026-12-30:

| About | Line | Meaning |
|---|---|---|
| 0.01 | `SourceStorage: UFS started through public IOStorageFamily interface` | the storage answers |
| 0.05 | `SourceStorage: Data disk started` | **the Data store is open; from here on writing is possible** |
| 0.05 | `tb321fu log: window at LBA ...` | the log has its place. Compare the number |
| 0.76 | `BSD root: disk...` | **root is chosen** |
| 0.77 | `mount-complete volume Macintosh HD` | root is mounted, read only |
| 1.4 | `mount-complete volume Data` | Data is mounted |
| 2.1 | `load_init_program: attempting to load /sbin/launchd` | the kernel is done |
| 3.7 | `phase 1` and `phase 2: Data is mounted by the kernel` | our `apfs_boot_util` answers for Apple's |
| 6.7 | `Early boot complete. Continuing system boot.` | launchd goes on to the desktop |

In stage `6a` the line `Data disk started` stands for a disk in memory. To compare a whole start with a good one of your own, use `lab/marks.py`.

After the first change only, leave `unixnu_ext` out: the driver does without it. If you make it later, the first start with it moves the header of the Data store there. **Before that start save the
641 blocks named in [STORAGE.md](../STORAGE.md)**; without them there is no way back to a kernel without the patches.

## 6. The everyday image

🟡 Only after `7p` works. Built with `RATE=120 CLOCK=1` and the set `A7dpu` of [`lab/args.sh`](../../lab/args.sh), and the device tree for eight cores (`dts/tb321fu.dts`, which `lab/stage.sh` switches on by itself).

### 6.1 Boot arguments

What the installed image gives the kernel. Each one is explained in [switches.md](switches.md#boot-arguments).

```
uefi-watchdog=1 usb-console=1 autoreset=900
native-ufs-root=1 native-source-storage=1 disable-watchdogd=1 sched_preemption_disable_debug_mode=0 interrupt-masked-debug-mode=0
apfs-boot-shim=1 sheng-log=1 sheng-data-persist=2 aks=1 offline-key-events=1 crash-trace=1
offline-mobile-graphics-load=1 offline-legacy-register=1 offline-legacy-gop=1 offline-legacy-unit-scale=2 offline-legacy-pm=1
offline-legacy-validate=1 offline-legacy-transfer=1 offline-legacy-phase=4 offline-legacy-cpu-present=1 fb-half=2 vsync=120
tb321fu-gpu=10 gpu-addon=1 smp=1 armcpu-spi-ipi=1 armcpu-self-ipi=1 fb-half-rate=60 fb-half-helpers=3 tb321fu-gpu-level=11
tb321fu-pointer=1 tb321fu-touch=4 tb321fu-remote=1 wifi=5 acm_fastsim=1 adsp=2 audio=4 dpu-scanout=2 vmm-hide=WindowServer
tb321fu-fast-cores=1 tb321fu-touch-screen=1 tb321fu-motion=1 tb321fu-fast-cache=1 tb321fu-bluetooth=1 bt_pcie_srs=2
bt-transport-override=3 cs-lazy=1 tb321fu-backlight=3 tb321fu-battery=2 aks-grace=-1 tb-sleep=1 tb-curve=2 tb-clock=1
```

`board.toml` adds `-v` and `vc-text=1` where they are set. For a first try leave out `tb-sleep=1 tb-curve=2 tb-clock=1`. **Never put `data-reset=1` here:** it empties Data at each start.

### 6.2 What is in the add-on

The kernel writes these files to Data (`/private/var/ngpu`, the jobs to `/Library`). `scripts/check-tb321fu-payload.py` checks names, modes and the first bytes of the firmware's sums.
The steps below use ZUI 17.0.12.136. See [CN .184](addon.md#cn-184-prc-inputs) for the other add-on profile and its limits.

| Mode | Files | From |
|---|---|---|
| 755 | `bootshim/apfs_boot_util` | UniXNU, required from stage 6a |
| 644 | `firmware/gen70900_sqe.fw`, `firmware/gen70900_zap.mbn`, `firmware/gmu_gen70900.bin` | your tablet: graphics |
| 755 | `GPUBundles/NativeAdrenoMetal.bundle/Contents/MacOS/NativeAdrenoMetal` | built: graphics driver |
| 644 | in the same bundle `Contents/Info.plist`, `Contents/_CodeSignature/CodeResources`; beside it `GPUBundles/NativeAdrenoMetal.publish` (empty) | built with it |
| 644 | `EFI/UniXNU/firmware/Wifi/` `amss.bin`, `m3.bin`, `board.bin`, `board-2.bin` | firmware: Wi-Fi |
| 755 | `bin/unixnu-wpa_supplicant` | built: Wi-Fi keys |
| 644 | `etc/wifi/wpa_supplicant.conf` | `package/wifi`; holds no network |
| 644 | `EFI/UniXNU/firmware/Adsp/` `adsp.mbn`, `adsp_dtb.mbn`, `aw88461_tb321fu.bin` | your tablet: sound processor, amplifiers |
| 755 | `audio/Tb321fuAudio.driver/Contents/MacOS/Tb321fuAudio` | built: sound |
| 644 | in the same bundle `Contents/Info.plist`, `Contents/_CodeSignature/CodeResources` | built with it |
| 644 | `EFI/UniXNU/firmware/Bluetooth/` `hmtbtfw20.tlv`, `hmtnv20.bin` | firmware: Bluetooth |
| 644 | `EFI/UniXNU/firmware/Video/vpu33_4v.mbn` | your tablet: video |
| 755 | `bin/tb321fu-video-test` | built: test program, can be left out |
| 755 | `bin/tb321fu-webcam` | built: camera |
| 644 | `bin/tb321fu-webcam.txt` | your tablet: the camera's settings. Private |
| 755 | `bin/tb321fu-loginturn`, `bin/raytracing` | `apps/login-turn`, `apps/raytracing` |
| 755 | `bin/unixnu-absentd` | UniXNU. Leave it in: without it the power service hangs |
| 644 | `logstream/logstream.sh` | `package/logstream` |
| 644 | `Library/LaunchDaemons/org.unixnu.tb321fu.` `awake`, `logstream`, `growdata`, `webcam` `.plist`; `Library/LaunchDaemons/org.unixnu.wifi.supplicant.plist` | `package/LaunchDaemons` |
| 644 | `Library/LaunchAgents/org.unixnu.tb321fu.loginturn.plist` | `package/LaunchAgents` |

Each built program must also be in the trust cache; `lab/pack-metal.sh` does that. The script starts from an older add-on, `addon-stay.bin`. `lab/make-addon.py` makes it from your own files, and the everyday
add-on too: **[addon.md](addon.md)**, with what can be left out and where each file comes from.

### 6.3 Start it and keep it

1. 🟡 `lab/run.sh dual`: macOS from memory. **Expect** the desktop, `tb321fu watchdog: macOS renews the deadline itself` after about 13 s, and a `ping` line every 10 s. **Stop if** the renewing is missing: the job `awake` did not run, and the tablet restarts after `autoreset`.
2. 🟡 The same once more, and choose Android in the menu.
3. 🔴 `lab/install-menu.sh check`, then `install`: writes `boot_a`. **Stop if** `check` complains.

What to test afterwards: [build-and-test.md](build-and-test.md#tests-on-the-tablet).

## 7. Ways back

From the mildest to the hardest. The first four need no buttons.

| Situation | Do | Writes |
|---|---|---|
| A stage runs or hangs | wait. The kernel's `autoreset`, or the hardware watchdog 30 s after its last ping, ends in fastboot | 🟢 |
| macOS runs, cable connected | `python3 lab/remote.py restart` (needs `tb321fu-remote=1`) | 🟢 no partition of Android |
| Android or TWRP runs | `adb reboot bootloader` | 🟢 |
| fastboot is deaf after a broken transfer | `lab/fbunstick.m` | 🟢 |
| Nothing for five minutes | hold Volume Down and Power for 10 to 20 s | 🟢 |
| The start menu is bad | `lab/install-menu.sh undo`, or flash your saved `boot_a` | 🔴 `boot_a` |
| The table is wrong | write your saved table back from TWRP | 🔴 Android's data and macOS are lost |

- In fastboot after a stage, `fastboot reboot` starts what is in `boot_a`: Android, as long as you have not installed the menu.
- The stage `routine` and a macOS that keeps its job `awake` running have no fixed end. Do not leave the tablet alone with a new stage.
- More: [TROUBLESHOOTING.md](../TROUBLESHOOTING.md), [debugging.md](debugging.md).

## Who owns the SMMU at the start

The main SMMU at `0x15000000`: 107 stream groups, 71 context banks. Unmatched streams fault. All starts we compared have this in common; bits 16 to 19 of `sCR0` differ between starts.

**At the handoff the firmware leaves one owner: the display** (streams `0x1c00` and `0x1c02`, group 3, bank 3, translation off). Our UEFI switches the translation off for the display's
streams (`ArmSmmuDetach` in `PlatformSec.c`), touches no other stream and has no storage driver. Everything else is set up by the kernel:

| Device | Stream | Group, bank | How we know |
|---|---|---|---|
| Display | `0x1c00`, `0x1c02` | 3, 3 | read, in all starts |
| USB console | `0x40` | 106, 70 | read. **Our own entry**, made with the first console line: highest free group, last bank |
| Storage | `0x60` | 105, 69 | read at stages 5a-smmu and 5a on the first author's tablet. Today's build does not print it: **inferred** |
| Wi-Fi | `0x1401` | 0, 68 | read, 2026-12-30 and 31, after `fastboot boot`. Translates 64 MiB |
| Sound processor | `0x1001`, `0x1081`, `0x1061` | bank 62 | read |
| Video | | bank 61 | read |
| Touch, sensors | `0xa3`; `0x1004`, `0x1084`, `0x1044`, `0x1064` | 1; 2, 4, 5, 6; all bank 70 | read; they share the console's bank |

After a start from the tablet's own storage there is no early console, so storage comes first and everything moves up by one: Wi-Fi has bank 69, storage therefore, inferred, group 106 and bank 70.
**So never write these numbers into a driver; let it look for a free place.** The graphics have an SMMU of their own at `0x03da0000`.

**Is the snapshot of stage 5a-smmu** (`scripts/ufs-cases/smmu-5a-smmu.txt`, 2026-12-08) **still right?** Its shape is: display, our console, storage not mapped. That fits all our
newer starts from memory, up to the moment when storage, Wi-Fi and sound begin. It is no picture of the running desktop. It comes from the first author's tablet, and the stage was not repeated with today's build.

**If stream `0x60` is already mapped to group 0, bank 0:** we never saw that. Wi-Fi takes group 0 in our starts from memory, so it was free. Why another loader leaves it so, we do not know; a UFS driver
of its own would be one explanation. What our code does then: `planUfsSmmuBank` (ShengUfs, `SmmuTakeover.h`) takes an existing entry only if it already points to one of
the highest eight banks and that bank is a 64-bit bypass bank. With bank 0 it stops with `conflicting UFS stream mapping`. A group of the type "bypass" is no way out: this firmware turns it into "fault".
So the choices are to take over the existing bank after checking that it is such a bypass, as ainexur68 reports in issue 1, or to use our UEFI. We tried only the second.

## Packed 64-bit fields and alignment (MHI)

**There is no hidden setting.** The event context of MHI has 64-bit fields at offsets that are only divisible by four, and our Wi-Fi driver reads and writes them with ordinary 8-byte accesses;
the compiler flags are all in `scripts/build-tb321fu-wifi.py`, and none concerns alignment. It works because of the kind of memory:

- The kernel does not switch alignment checks on (`SCTLR_EL1.A` is clear). Unaligned accesses to **normal** memory are then allowed, cached or not. To **device** memory they always fault.
- The structures lie in one block of 64 MiB that the driver maps with `kIOMapWriteCombineCache` (`package/wifi/Tb710fuWifiDriver.cpp`). For RAM that is normal, uncached memory. Only the chip's registers are mapped with `kIOMapInhibitCache`.
- **XNU decides by the address whether something is RAM.** For an address that `is_dram_addr` does not accept, `kIOMapWriteCombineCache` gives device memory. The RAM we use outside the kernel's own window is accepted only through `patches/xnu-12377/tb321fu-memory-outside.patch`; without that, a cleared buffer there ended in an alignment fault.

With an alignment fault in MHI, look at three things: is that patch in the kernel, does the buffer lie in RAM the kernel knows, and is it mapped with write-combine and not with inhibit? That the
fault reported in issue 1 comes from there is a **guess**. The syndrome in the panic shows it: an alignment fault has the fault status `0x21`. Clear such memory with plain 8-byte stores, not with `dc zva`, which faults on device memory too.

## Open gaps

- No run of stages 5a-hc to 6c with today's code, and no record of them from the 256 GB tablet.
- No reading of the SMMU right at the handoff with today's build; group and bank of the storage are inferred.
- An add-on with other firmware than ours, or with groups left out, was made only on the Mac, never started ([addon.md](addon.md)).
- No script for the first partition change, and no whole build from an empty folder since the SoC repository vanished.
- Whether the firmware builds to the same bytes elsewhere, and which Xcode made each part, is not known.
- Any other TB321FU, any other size, any other version of ZUI: unknown.
