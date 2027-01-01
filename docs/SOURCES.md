# Where the parts come from

This repository continues [wzfh001/unixnu-y700-gen3](https://github.com/wzfh001/unixnu-y700-gen3), with its history. It needs
[UniXNU](https://github.com/UniXNU/UniXNU) at the commit in `upstream.toml`.

| Part | From |
|---|---|
| `drivers/Ath12kWifi` | [UniXNU/Ath12kWifi](https://github.com/UniXNU/Ath12kWifi), partly by way of the TB710FU port; changed here |
| `package/wifi`, most of `package/audio`, `hal` | the TB710FU port (BSD-2-Clause-Patent), [limingerf/UniXNU-tb710fu](https://github.com/limingerf/UniXNU-tb710fu) |
| `dualboot`, `package/bluetooth` around `qca`, `Tb321fuSensors.cpp`, `Tb321fuFastRpc.cpp`, several `patches/xnu-12377/erhai-*` and `tb321fu-*` | [Nothing1024/y700-gen3-macos](https://github.com/Nothing1024/y700-gen3-macos) |
| credential manager roots, two `patches/xnu-12377` files | [breezeczz/UniXNU-caihong](https://github.com/breezeczz/UniXNU-caihong) |
| `patches/xnu-12377/jetsam-thread-wake-guard.patch`, `kqueue-wl-discover-only.patch` | [UniXNU](https://github.com/UniXNU/UniXNU/pull/435), commit `4a9aab78`, by Sharky Wang; copied unchanged. UniXNU's licence is BSD-2-Clause-Patent; the files they change are Apple's XNU (APSL-2.0). The patches name no licence themselves |
| `patches/xnu-12377/tb321fu-shared-region-pager-interrupted-peek.patch` | by GitHub user ivkiwi, [Nothing1024/y700-gen3-macos](https://github.com/Nothing1024/y700-gen3-macos) pull request 10, commit `7c65eca1` (also UniXNU/UniXNU pull request 448); the counter and comments were added here. The file names no licence, that repository's is BSD-2-Clause-Patent |
| `patches/xnu-12377/erhai-libkern-signed-block-descriptors.patch` | by lateautumn233, Droid-VM-UniXNU/macOS-DroidVM `patches/xnu-12377/0048`, commit `1168d2bb`; brought here by [ainexur68](https://github.com/ainexur68) with pull request 7, unchanged. It changes Apple's XNU (APSL-2.0) and names no licence itself |
| `patches/xnu-12377/erhai-k273-pipe2-retval-abi.patch`, `erhai-k273-pipe2-clofork.patch` | by Leo Zhang, [lenzhang/UniXNU-xiaomipad8pro](https://github.com/lenzhang/UniXNU-xiaomipad8pro) `patches/k273/0002` and `0003`, commit `e6b67916`; pull request 7, unchanged. That repository keeps its patch series for the BSD-licensed trees under BSD-2-Clause-Patent |
| `patches/xnu-12377/erhai-bsd-darwin26-clofork-at-syscalls.patch`, `erhai-persona-pidinfo-audit-token.patch`, `erhai-work-interval-macos-create2-priv.patch`, `erhai-work-interval-release-tg-disposal.patch` | by yzddmr6 and EnglandLobster, [yzddmr6/onepluspad-2pro-macos](https://github.com/yzddmr6/onepluspad-2pro-macos), whose NOTICE puts its XNU patches under APSL-2.0; the same lines are in [Nothing1024/y700-gen3-macos](https://github.com/Nothing1024/y700-gen3-macos). Pull request 7, unchanged. The new file `k27_fd_clofork.h` names BSD-2-Clause-Patent |
| `patches/xnu-12377/erhai-kmem-alloc-contig-ungobble.patch` | first from [lenzhang/UniXNU-xiaomipad8pro](https://github.com/lenzhang/UniXNU-xiaomipad8pro), commit `2438556c` (its author line says "UniXNU-piano"), taken from [Nothing1024/y700-gen3-macos](https://github.com/Nothing1024/y700-gen3-macos), commit `fbec736c`; code unchanged. The file names no licence. The first repository, Copyright (c) 2026, Leo Zhang, is GPL-2.0-or-later and says that its patch series for the BSD-licensed trees stays BSD-2-Clause-Patent; the second is BSD-2-Clause-Patent |
| direct display output, after | [kerrinz/UniXNU-zorn](https://github.com/kerrinz/UniXNU-zorn) |
| `package/bluetooth/qca` | see its `NOTICE.md` (GPL-2.0-only and APSL-2.0 parts) |
| `package/input/novatek` | see its `NOTICE` (Apache-2.0) |
| `package/video` | see its `UPSTREAM`: the TB710FU port (files that name BSD-2-Clause-Patent or GPL-2.0-only themselves), [UniXNU/QcomIris](https://github.com/UniXNU/QcomIris), Linux 7.3.3, UniXNU-baldur. **Links GPL-2.0-only code into the kernel** |
| ideas of `patches/ufs/0008`, new code | [UniXNU/ShengUfs](https://github.com/UniXNU/ShengUfs) (BSD-2-Clause-Patent) |
| `patches/ufs/0008`: wake only when somebody waits | [ainexur68](https://github.com/ainexur68), pull request 4 (commit `c829301f`), which names ShengUfs' waiting queue as its model |
| `package/gpu/Gpu.cpp`, `package/power/Tb321fuClocks.cpp`: one wake for several kicks; `tests/extras/wake-coalescing-test.py` | [ainexur68](https://github.com/ainexur68), pull request 4; the guard against losing the core between the flag and the wake is ours |
| shape of `package/power/Tb321fuMemory.cpp`, light rules in `package/input` | UniXNU-baldur (BSD-2-Clause-Patent) |
| `package/usb/Tb321fuUsb3.cpp` | order of the start after bmk-keyeast/UniXNU-tb710fu (BSD-2-Clause-Patent), rewritten; the PHY's table from this tablet's own device tree; PS5169 facts read in this tablet's published kernel and in Linux (GPL, not copied) |
| `package/power/Tb321fuSystemCache.cpp` | Linux's `llcc-qcom.c`, `a6xx_gpu.c` and `interconnect/qcom/sm8650.c` (GPL-2.0-only) |
| `package/camera`, `apps/webcam`, `tests/camera` | Linux's `camcc-sm8650`, `i2c-qcom-cci` and `camss` (GPL-2.0-only); supply order and voltages as the tablet's own driver has them. How the webcam describes itself follows `Tb710fuVirtualUvc.cpp` by breezeczz and bmk-keyeast (BSD-2-Clause-Patent) |
| AirDrop's Bluetooth settings | found by Y700-5th-Gen-macOS and onepluspad-2pro-macos |
| `apps/touch-keyboard/src`, `apps/pin-lock/original` | the [OPPO Pad Mini project](https://github.com/GuangYiDing/OPPO-Pad-Mini-macOS-Release) (BSD-2-Clause-Patent). `adapt.py` and `port.py` make our versions from it |
| deep sleep: `package/power/Tb321fuChipSleep.h`, `Tb321fuUfsPark.h`, `Tb321fuBatteryTime.h`, order of the steps | after the OPPO Pad Mini project (BSD-2-Clause-Patent), with this chip's registers. Its texts also named the sound processor and the storage as things that must rest first |
| charge limit: `package/power/Tb321fuChargeLimit.h`, `Tb321fuSmc.cpp`, `Tb321fuSmcKeys.h` | the shape of the limit (two wishes, the lower one holds; a raised limit charges at once), what macOS is told, and the rules of the key `CHLS` follow the [OPPO Pad Mini project](https://github.com/GuangYiDing/OPPO-Pad-Mini-macOS-Release), pull request 322 (BSD-2-Clause-Patent); it names yzddmr6/onepluspad-2pro-macos and Linux's `macsmc-power` as its own sources. The code is new |
| charge limit: which message the charger understands | property `0x1c`, read in the tablet's own kernel module and charger firmware (Lenovo's `charging_enable`). [Nothing1024/y700-gen3-macos](https://github.com/Nothing1024/y700-gen3-macos) was read as a source of facts only: it uses property `0x18`, which writes permanent memory and is **not** used here |
| order in `package/camera/Tb321fuCameraOff.h` | read in Linux (GPL-2.0-only): which clocks, and in which order they, the power switch and the clock source stop. Written by us after it, so the file is GPL-2.0-only too |
| the display in a deep sleep, `package/power/Tb321fuScreenRest.h` | after the OPPO Pad Mini project, UniXNU-sheng and [breezeczz/UniXNU-caihong](https://github.com/breezeczz/UniXNU-caihong) (all BSD-2-Clause-Patent) |
| cores off, `ArmCpuSleep.h` | UniXNU's ArmCpu |
| register facts of the deep sleep | read in Linux (`rpmh-rsc.c`, `gcc-sm8650.c`, `gpucc-sm8650.c`, `interconnect/qcom/sm8650.c`, `ufs-qcom.c`), and read out of this tablet's own recovery while it slept |
| the graphics' restart after a hang: `tb321fu_gpu_mend` in `package/gpu/Gpu.cpp`, `cut` in `GpuRest.h` | the order of the steps read in Linux (`a6xx_gpu.c`, `a6xx_gmu.c`, `gdsc.c`; GPL-2.0-only), written from the facts, no code copied. That a reset under a running controller restarts the whole chip was found by UniXNU-sheng (`GpuPowerProbe.cpp`) |
| ray tracing, `patches/nativemetal/0009`, `0010`, `0011`, `0015`, `0016`, `0017`, `0020` | ours (MIT, as NativeMetal). Mesa's ray query code and tree shaders (MIT) were read while planning; no line of theirs is in it, compared by script on 2026-12-30 for `0009`. The triangle test follows Woop, Benthin and Wald, "Watertight Ray/Triangle Intersection", 2013 |
| `patches/nativemetal/0012` to `0014` | ours (MIT). The order of the depth modes in `0013` follows Mesa's `tu6_build_depth_plane_z_mode` (MIT) |
| `patches/nativemetal/0018`, `tests/gpu/xr10-client-probe.m`, `xr10-fallback-test.py` | [ainexur68](https://github.com/ainexur68), pull request 3 (BSD-2-Clause-Patent); two changes in the patch are ours |
| the chip's ray instruction, `patches/nativemetal/0019`, `0021`, `0022`, `tests/gpu/ray/hw.mm`, `chip_node.metal` | ours (MIT), **with parts taken from Mesa** (MIT): node format, packing of the boxes, meaning of the results, the commands around a dispatch. Copyright Bas Nieuwenhuizen (2021), Friedrich Vock (2022), Valve Corporation (2024); the notice is in `cpp/ray/ray_hardware.metal` and `cpp/ray/ray_chip.metal` and must stay. `0023` and `0024` are ours alone (MIT) |
| the graphics' speed curve, `package/gpu/GpuCurve.h` | ours (BSD-2-Clause-Patent). **The idea to be woken by a touch and by a waiting picture is that of UniXNU-sheng's graphics governor** ([UniXNU/UniXNU-sheng](https://github.com/UniXNU/UniXNU-sheng), BSD-2-Clause-Patent); no code of it is used. How Android and Linux do it was read in Qualcomm's `governor_msm_adreno_tz.c` and `adreno_gen7_gmu.c` and in Linux's `msm_gpu_devfreq.c` (GPL-2.0-only), facts only |
| fingers spread evenly over the pictures, `package/input/FingerBeat.h` | the idea and its four times (5, 2, 20 and 8 ms) are Android's, "resampling" in its `InputConsumer` (Apache-2.0); the code is new |
| `patches/xnu-12377/tb321fu-game-mode.patch` | ours, a change to Apple's XNU (APSL-2.0) |
| the clock at 24 MHz, `patches/xnu-12377/tb321fu-timebase-lasting.patch`, `tb321fu-timebase-switch.patch` | changes to Apple's XNU (APSL-2.0), our own version of cures others found. The scaled clock itself comes from macOS-DroidVM (its patch 0042) by way of [UniXNU](https://github.com/UniXNU/UniXNU); we did not read macOS-DroidVM's licence, and its patch is not copied here. Reading without the kernel's help and keeping changed pages valid: UniXNU, commits `c8298fbb`, `da1f780f`, `9bcb6de3`, `a722990f` (BSD-2-Clause-Patent). The faults with the end of a page and with the note of checked pages: the OPPO Pad Mini port, commit `404100797`, patches 0088 and 0044 (BSD-2-Clause-Patent) |
| `tests/clock` | ours (BSD-2-Clause-Patent). `gen.py` cuts the tested functions out of your own kernel sources; none of Apple's code is here |
| `apps/tablet-controls` | ours (BSD-2-Clause-Patent). The words of the keyboard's settings and the PIN's rules come from the OPPO Pad Mini project's programs (BSD-2-Clause-Patent) |
| `patches/nativemetal/0025`, `apps/raytracing` | ours (MIT) |
| `patches/nativemetal/0026` to `0033` | ours (MIT). Places in a pixel and barycentric values after Mesa's ir3 and turnip, packet and register numbers from Mesa's descriptions (MIT) |
| `patches/nativemetal/0048` to `0112` | ours (MIT; `0094` and `0096` BSD-2-Clause-Patent). Register and format facts in `0049`, `0065`, `0067`, `0074` and `0088` from Mesa's descriptions (MIT). `0050` follows a change in NativeMetal `2ff51c4` (BSD-2-Clause-Patent). The comparison of places in `0106` follows M. Connor and P. Kumar, "Fast construction of k-nearest neighbor graphs for point clouds", 2010: the method, no code. What Metal answers was measured on an Apple M3 with our own programs |
| `patches/adreno740/0003`, `0004` | ours (BSD-2-Clause-Patent) |
| `patches/unixnu/rust-pac-rewrite-jump-tables.patch` | ours, a change to a script of UniXNU (BSD-2-Clause-Patent) |
| `unixnu-absentd`, built into the image | [UniXNU](https://github.com/UniXNU/UniXNU), `scripts/absent-service` (BSD-2-Clause-Patent); not copied here |
| `tests/sleep/linux` | ours, for use in a Linux kernel: `roads.c`, `roads2.c`, `arm.c`, `qdss.c` and `nap.cpp` are GPL-2.0-only |
| table arithmetic `lab/split.py` needs | [CharlesGool/tb321fu-android-armada-dualboot](https://github.com/CharlesGool/tb321fu-android-armada-dualboot) (MIT, not included) |

**The Wi-Fi driver names no licence.** `drivers/Ath12kWifi` is UniXNU's own driver, [UniXNU/Ath12kWifi](https://github.com/UniXNU/Ath12kWifi): of the 303 files here,
263 are the same as a version there and 33 are changed ones. That repository has no licence file, and nearly all its files name none. Eight files say BSD-2-Clause-Patent and one GPL-2.0. UniXNU's
other drivers have a licence file, some BSD-2-Clause-Patent and those with Linux code GPL-2.0, so either is possible here. The question is
[open there](https://github.com/UniXNU/Ath12kWifi/issues/17). Until it is answered, ask before you reuse the driver.

**The TB710FU port:** its owner [answered on 2026-12-27](https://github.com/limingerf/UniXNU-tb710fu/issues/47) that its board files are under BSD-2-Clause-Patent, as their headers say. That covers
the sound, `hal` and `package/wifi` files used here. A licence file for that whole repository is still to come.

## What is not here, and must not be added

Apple's system files, any image with Apple's kernel, firmware from the tablet (`proprietary-files.txt` says which files are needed and
`docs/EXTRACT-STOCK.md` how to take them from your own), the tablet's chip id, sensor and calibration files, the camera sensors' settings lists (Lenovo's), partition dumps, account
files. Images from `lab/stage.sh` and `lab/dual.sh` hold several of these: **never share an image**.
