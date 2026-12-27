# Where the parts come from

This repository continues [wzfh001/unixnu-y700-gen3](https://github.com/wzfh001/unixnu-y700-gen3), with its history. It needs
[UniXNU](https://github.com/UniXNU/UniXNU) at the commit in `upstream.toml`.

| Part | From |
|---|---|
| `drivers/Ath12kWifi` | [UniXNU/Ath12kWifi](https://github.com/UniXNU/Ath12kWifi), partly by way of the TB710FU port; changed here |
| `package/wifi`, most of `package/audio`, `hal` | the TB710FU port (BSD-2-Clause-Patent), [limingerf/UniXNU-tb710fu](https://github.com/limingerf/UniXNU-tb710fu) |
| `dualboot`, `package/bluetooth` around `qca`, `Tb321fuSensors.cpp`, `Tb321fuFastRpc.cpp`, several `patches/xnu-12377/erhai-*` and `tb321fu-*` | [Nothing1024/y700-gen3-macos](https://github.com/Nothing1024/y700-gen3-macos) |
| credential manager roots, two `patches/xnu-12377` files | [breezeczz/UniXNU-caihong](https://github.com/breezeczz/UniXNU-caihong) |
| direct display output, after | [kerrinz/UniXNU-zorn](https://github.com/kerrinz/UniXNU-zorn) |
| `package/bluetooth/qca` | see its `NOTICE.md` (GPL-2.0-only and APSL-2.0 parts) |
| `package/input/novatek` | see its `NOTICE` (Apache-2.0) |
| `package/video` | see its `UPSTREAM`: the TB710FU port (files that name BSD-2-Clause-Patent or GPL-2.0-only themselves), [UniXNU/QcomIris](https://github.com/UniXNU/QcomIris), Linux 7.3.3, UniXNU-baldur. **Links GPL-2.0-only code into the kernel** |
| ideas of `patches/ufs/0008`, new code | [UniXNU/ShengUfs](https://github.com/UniXNU/ShengUfs) (BSD-2-Clause-Patent) |
| shape of `package/power/Tb321fuMemory.cpp`, light rules in `package/input` | UniXNU-baldur (BSD-2-Clause-Patent) |
| `package/usb/Tb321fuUsb3.cpp` | order of the start after bmk-keyeast/UniXNU-tb710fu (BSD-2-Clause-Patent), rewritten; the PHY's table from this tablet's own device tree; PS5169 facts read in this tablet's published kernel and in Linux (GPL, not copied) |
| `package/power/Tb321fuSystemCache.cpp` | Linux's `llcc-qcom.c`, `a6xx_gpu.c` and `interconnect/qcom/sm8650.c` (GPL-2.0-only) |
| `package/camera`, `apps/webcam`, `tests/camera` | Linux's `camcc-sm8650`, `i2c-qcom-cci` and `camss` (GPL-2.0-only); supply order and voltages as the tablet's own driver has them. How the webcam describes itself follows `Tb710fuVirtualUvc.cpp` by breezeczz and bmk-keyeast (BSD-2-Clause-Patent) |
| AirDrop's Bluetooth settings | found by Y700-5th-Gen-macOS and onepluspad-2pro-macos |
| `apps/touch-keyboard/src` | the OPPO Pad Mini project, see its `LICENSE` |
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
