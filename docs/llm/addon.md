# The add-on: making it from your own files

The add-on (`NGPUADD2`) is the packet of files the start image brings along: firmware the kernel's drivers need before the disk is there, and programs and jobs
for the Data volume. `lab/make-addon.py` makes it from nothing. The list of what goes in is `lab/addon-parts.txt`: name, mode, where each file comes from, and
size and sum of the firmware we use. Neither holds a file of Lenovo, Qualcomm or Apple, and **the add-on you make must not be shared**, nor an image with it.

For CN ZUXOS 1.5.10.184_ST_260208 see [the separate PRC inputs](#cn-184-prc-inputs). The original commands below use the author's .136 set.

**Proven on 2027-01-01, on the Mac:** from the author's partition images and built parts it makes `addon-stay.bin` (26 files) and the everyday add-on (36 files) byte for byte as
`lab/pack-metal.sh` had made them. The graphics driver inside the old `addon-stay.bin` was no longer there as a build; it was taken out of that file, so for this one part
the comparison says nothing. **Not tried:** an add-on with other firmware, or one with groups left out, on a tablet.

## What goes in

`stay` is what `lab/pack-metal.sh` starts from; it replaces graphics driver and sound plug-in by the newest and adds the groups marked "everyday". You can also make the everyday add-on in one go.
"Can be left out" means: the payload check passes without it, and the driver or program is made to do without. We have run images without some of them, early in the port, not without each.

| Group | Files | From | Can be left out | Without it |
|---|---|---|---|---|
| start | `bootshim/apfs_boot_util` | built | no | from stage 6a on `launchd` panics: Apple's own tool cannot make a VM volume on this root |
| jobs | `awake` and, everyday, `growdata` | this repository | no | no `awake`: the kernel's safety restart comes after `autoreset` seconds |
| graphics | `gen70900_sqe.fw`, `gen70900_zap.mbn`, `gmu_gen70900.bin`; the driver bundle and its marker `NativeAdrenoMetal.publish` | vendor_a; built | no, from stage 7l on | no Metal, no desktop |
| standin (everyday) | `unixnu-absentd` | built (UniXNU) | the check allows it, **do not** | the power service stops within the first hours |
| wifi | `amss.bin`, `m3.bin`, `board-2.bin`, `board.bin`; `unixnu-wpa_supplicant`, its settings and job | linux-firmware; built; this repository | yes, whole | no Wi-Fi and no AirDrop. Start with `wifi=0` |
| sound | `adsp.mbn`, `adsp_dtb.mbn`, `aw88461_tb321fu.bin` | modem_a, vendor_a | yes, whole | the sound processor does not start: no sound, **no battery level, no charge limit, no turning by the sensors, and the memory does not rest in a sleep** |
| speaker | `Tb321fuAudio.driver` | built | yes | no sound output in macOS. It only travels in the add-on: copy it once by hand from `/private/var/ngpu/audio` to `/Library/Audio/Plug-Ins/HAL` |
| bluetooth | `hmtbtfw20.tlv`, `hmtnv20.bin` | bluetooth_a | yes, whole | no Bluetooth. Start without `tb321fu-bluetooth=1` |
| video (everyday) | `vpu33_4v.mbn` | vendor_a | yes | macOS decodes video with the processor |
| webcam (everyday) | program, settings, job | built; your camera files | yes, whole | no camera. [How to get the settings](#the-webcams-settings) |
| loginturn, raytracing, videotest, log | | built, this repository | yes | the login picture does not turn; no list of ray tracing apps; no test program; no log over the cable |

## 1. Read your tablet's partitions

Reading only. You need root over adb, as in a recovery system (TWRP here). `_a` is the slot we use; with Android on slot b (`getprop ro.boot.slot_suffix`) take `_b` and give the copies the names below.

```sh
mkdir stock && cd stock
adb exec-out "cat /dev/block/by-name/modem_a" > modem_a.img             # FAT16: the sound processor's firmware
adb exec-out "cat /dev/block/by-name/bluetooth_a" > bluetooth_a.img     # FAT16
adb exec-out "cat /dev/block/mapper/vendor_a" > vendor_a.img            # EROFS, inside super
adb shell "sha256sum /dev/block/by-name/modem_a"; shasum -a 256 modem_a.img     # and so for each: they must be equal
```

We took ours out of full copies of the partitions, made beforehand, not with these lines. If `/dev/block/mapper/vendor_a` is not there, take `vendor_a` out of your copy of `super` with Android's `lpunpack`.
Instead of an image each can be a folder with the same paths in it, such as `stock/vendor_a/firmware/gmu_gen70900.bin`.

| In the add-on | In the tablet | In running Android (by the usual mount places, not checked) |
|---|---|---|
| `firmware/gen70900_sqe.fw`, `gen70900_zap.mbn`, `gmu_gen70900.bin` | vendor_a `/firmware/` | `/vendor/firmware/` |
| `Video/vpu33_4v.mbn` | vendor_a `/firmware/vpu33_4v.mbn`, **not** `vpu33_4v_unsigned.mbn` | the same |
| `Adsp/aw88461_tb321fu.bin` | vendor_a `/firmware/aw882xx_acf.bin`, only renamed | the same |
| `Adsp/adsp.mbn`, `adsp_dtb.mbn` | modem_a `/image/adsp.mdt` with `adsp.b00` to `.b56`, and `adsp_dtb.mdt` with its parts; `make-addon.py` joins them and checks each part against the header | `/vendor/firmware_mnt/image/` |
| `Bluetooth/hmtbtfw20.tlv` | bluetooth_a `/image/hmtbtfw20.tlv` | `/vendor/bt_firmware/image/` |
| `Bluetooth/hmtnv20.bin` | bluetooth_a `/image/hmtnv20_Kirby_prc.bin`, renamed. `hmtnv20_Kirby_row.bin` is there too, for tablets sold outside China by its name; we never used it | the same |

With `--linux` the Wi-Fi files are **not** the tablet's: the public chip firmware refuses the tablet's own board files (`modem_a /image/kiwi/bdwlan*`), it stops answering.

### CN .184 PRC inputs

For TB321FU_PRC running Android 16, ZUXOS `1.5.10.184_ST_260208` (ZUI incremental `17.5.10.184_ST_260208`), give `--cn-184` instead of `--linux DIR`.

```sh
python3 lab/make-addon.py check
python3 tests/test-cn184.py
python3 lab/make-addon.py make --cn-184 --stock stock --built built --for everyday --without webcam addon.bin
```

The [CN table](../../scripts/tb321fu_cn184.py) lists the paths, sizes and full SHA-256 values for both the maker and the payload check.
The desktop's SQE length selects one set for all groups in the payload. Its full hash and its matching ZAP are required.
Stages without SQE retain the original checks. Leave an optional group out whole. `--other-firmware` cannot be combined with `--cn-184`.

All four Wi-Fi files come from `modem_a:/image/kiwi/`. Use `amss20.bin` as `amss.bin`, `phy_ucode20.elf` as `m3.bin`,
`bdwlan_prc_kirby.elf` as `board.bin` and `regdb.bin` under its own name. The last two also make `board-2.bin` as in
[8gkgcom's PRC recipe](https://github.com/8gkgcom/y700-gen3-macos-boe/blob/5a621544ee4a33343a699f8342bfe88380fafe92/radio.py).
The add-on has one more file than the original with Wi-Fi. Both Bluetooth NVM files have the same size. Only PRC belongs here.

**2027-01-02, only the form checked on this branch.** The [ten stock measurements](https://github.com/PolCPP/unixnu-y700-gen3/issues/1#issuecomment-8286264038)
include ROW for comparison. These reports come from different ports.

| Tablet | Panel | Last reported result | Clean checkout of this branch |
|---|---|---|---|
| TB321FU_PRC 16 GB / 512 GB, CN .184 | Unconfirmed | [Desktop](https://github.com/Nothing1024/y700-gen3-macos/issues/1#issuecomment-8070192114) and [Wi-Fi](https://github.com/PolCPP/unixnu-y700-gen3/issues/1#issuecomment-8286264038) on Nothing1024 | Untested |
| TB321FU_PRC 12 GB / 256 GB, CN .184 | BOE NT36523 | [Finder and Wi-Fi on 0038E](https://github.com/PolCPP/unixnu-y700-gen3/issues/1#issuecomment-8288079033) | Untested |

The stock `006.dtb` in `board.toml` and CSOT touch image in `build-tb321fu-legacy-display.py` still refer to .136.
The layout checker pairs 12/256 with .136 and 16/512 with .184. A matching add-on cannot establish the panel, RAM map or partition layout. Stop at a mismatch.

## 2. Wi-Fi firmware

From [linux-firmware](https://gitlab.com/kernel-firmware/linux-firmware), folder `ath12k/WCN7850/hw2.0`, all three from commit `6fb332659360` (2026-03-17). Newer versions have another `board-2.bin`, which we have not tried; older ones other chip firmware.
`board.bin` is no file there: it is one entry of `board-2.bin`, and `make-addon.py` takes it out.

```sh
mkdir linux && cd linux
for f in amss.bin m3.bin board-2.bin; do curl -fLO https://gitlab.com/kernel-firmware/linux-firmware/-/raw/6fb33265936075ee1bb5a31786a4fe1b30fdd001/ath12k/WCN7850/hw2.0/$f; done
```

The three files of this commit have the sums we use (fetched on 2027-01-01 from a copy of linux-firmware on GitHub, `endlessm/linux-firmware`, as GitLab refused more downloads for an hour).

## 3. What you build

Put all of it into one folder, here `built/`. `UniXNU` is your checkout, `device` this repository. Each program is signed ad hoc with 4 KiB pages, and its code hash must be in the trust cache.

| In `built/` | Command |
|---|---|
| `apfs_boot_util` | `xcrun clang -target arm64e-apple-macos27.0 -isysroot "$(xcrun --show-sdk-path)" -O2 -Wall -Werror UniXNU/scripts/macos-boot-shims/apfs_boot_util.c -o built/apfs_boot_util`, then `codesign --force --sign - --pagesize 4096 --identifier org.unixnu.apfs_boot_util built/apfs_boot_util` |
| `NativeAdrenoMetal.bundle/` | the step "metal" of `.github/workflows/package.yml`, or `lab/build-metal.sh` |
| `Tb321fuAudio.driver/` | `python3 device/scripts/build-tb321fu-audio-hal.py built` |
| `unixnu-wpa_supplicant` | in `device/drivers/Ath12kWifi`: `python3 tools/fetch-sources.py`, `python3 tools/prepare-supplicant.py`, `python3 tools/build-supplicant.py --target macos`; copy `out/wpa-macos/bin/wpa_supplicant`, then `codesign --force --sign - --pagesize 4096 --identifier org.unixnu.wifi.supplicant --entitlements empty.plist built/unixnu-wpa_supplicant`, where `empty.plist` is a property list with an empty dictionary |
| `unixnu-absentd` (everyday) | `python3 UniXNU/scripts/absent-service/build.py absent macos27`, then copy `absent/bin/unixnu-absentd` |
| `tb321fu-webcam`, `sensors.txt` (everyday) | `apps/webcam/build.sh`; [below](#the-webcams-settings) |
| `tb321fu-loginturn` (everyday) | `apps/login-turn/build.sh` |
| `tb321fu-video-test` (everyday) | `tests/video/build-test.py` |

Built again on 2027-01-01: sound plug-in and `unixnu-absentd` came out with the same bytes; `apfs_boot_util` and `wpa_supplicant` with the same code but another signature, so another code hash. That is no fault. Use the hashes `make-addon.py` prints.
The steps `fetch-sources.py` and `prepare-supplicant.py` were not run again.

## 4. Make it and check it

```sh
python3 lab/make-addon.py check                                                                        # the script itself, with made-up files
python3 lab/make-addon.py make --stock stock --linux linux --built built --for stay addon-stay.bin     # or: --for everyday addon-surfaces.bin
python3 lab/make-addon.py make --stock stock --linux linux --built built --for everyday --without webcam,bluetooth addon.bin
python3 lab/make-addon.py list addon-stay.bin                                                          # mode, size, start of the sum, name
python3 UniXNU/scripts/trust-append-module.py trustcache.bin trustcache-new.bin HASH...                # the hashes it printed
```

`scripts/check-tb321fu-payload.py --stage 7p` then checks the whole payload, the add-on with it. `addon-stay.bin` alone does not pass there, and need not: the jobs of today are not in it.
Start with few groups (start, jobs, graphics, standin), then add sound, Wi-Fi and the rest one by one. `lab/pack-metal.sh` takes the everyday parts as given; take out of your copy what you leave out.

## The webcam's settings

`apps/webcam/sensors.py` makes `sensors.txt` from two files of your own tablet, in vendor_a `/lib64/camera` (Android: `/vendor/lib64/camera`). It only reads them, contains no setting itself, and finds the lists by their contents:

```sh
python3 apps/webcam/sensors.py check
for s in txd_sc820cs_front lce_gc13a0_main; do f=com.qti.sensormodule.kirby_$s.bin; dump.erofs --path=/lib64/camera/$f --cat stock/vendor_a.img > $f; done
python3 apps/webcam/sensors.py com.qti.sensormodule.kirby_txd_sc820cs_front.bin com.qti.sensormodule.kirby_lce_gc13a0_main.bin built/sensors.txt
```

Expect `front: 144 settings for 1632 x 1224, 2 for the start` and `rear: 497 settings for 2104 x 1560, 1 for the start` with ZUI 17.0.12.136. Other numbers are no fault by themselves. **Proven:** the four lists are the same as in the file our webcam runs with, which had been made by hand.

| Part of `sensors.txt` | From | The same in every tablet? |
|---|---|---|
| `[front]`, `[front on]`, `[rear]`, `[rear on]`: registers, values, pauses | the camera files | by all we know, with the same Android version and the same sensors: the files are part of vendor_a. Compared on one tablet only |
| exposure, gain, white balance | not in the file: the program works them out from the picture | |
| `[rear lens]`: the motor's address, its start values and range | also in the rear camera's file, in another form, which `sensors.py` does **not** read | as above |
| `[rear lens]`: `identity` | read from the motor | probably |
| `[rear lens]`: `far` and `near` | a calibration memory in the camera module | **no, each camera has its own** |

Without `[rear lens]` the lens stays at rest, and the camera works with a fixed focus. Our tool for reading motor and calibration is not published. Never take these numbers from another tablet.

- **Only two sensors are supported:** SC820CS in front, GC13A0 at the back. The vendor partition also has files for others (`s5k4h7`, `ov13b10`), so some tablets may have them. `sensors.py` refuses those, and `camera.c` would need their start order and exposure registers. Which ones you have: `adb logcat -d | grep -i kirby_` after opening Android's camera (**a guess**, not tried).
- The result is Lenovo's. Keep it to yourself; `sensors.py` makes it readable for you alone.

## Firmware that is not ours

These are the checks for ZUI 17.0.12.136. The CN .184 profile checks size and the full SHA-256 for each firmware file on the host.

| Files | The kernel | `check-tb321fu-payload.py` |
|---|---|---|
| graphics (`sqe`, `zap`, `gmu`) | size and whole sha256, `package/gpu/Gpu.cpp` | the same |
| `adsp.mbn`, `adsp_dtb.mbn` | exact size, `package/audio/Tb710fuAdspFirmware.c`; then the form, and the chip checks the signature | start of the sha256 |
| `vpu33_4v.mbn` | form, limits of size and memory; the chip checks the signature; prints the sum's start | start of the sha256 |
| `aw882xx_acf.bin` | form | start of the sha256 |
| Bluetooth | only that it is smaller than 1 MiB | start of the sha256 |
| Wi-Fi | magic number and limits of size | start of the sha256 |

So another VPU, Bluetooth, amplifier or Wi-Fi file is stopped only by the check on the computer, not by the kernel. In the original `--linux` recipe, `--other-firmware` lets the maker pack a different file if its form is right. It does not override the payload check.
To compare without sending any file, report `shasum -a 256`, the size of each file and `getprop ro.build.display.id`.
