# Where the parts come from

This repository continues [wzfh001/unixnu-y700-gen3](https://github.com/wzfh001/unixnu-y700-gen3), with its history. It needs
[UniXNU](https://github.com/UniXNU/UniXNU) at the commit in `upstream.toml`.

| Part | From |
|---|---|
| `drivers/Ath12kWifi`, `package/wifi`, most of `package/audio`, `hal` | the TB710FU port, [limingerf/UniXNU-tb710fu](https://github.com/limingerf/UniXNU-tb710fu) |
| `dualboot`, `package/bluetooth` around `qca`, `Tb321fuSensors.cpp`, `Tb321fuFastRpc.cpp`, several `patches/xnu-12377/erhai-*` and `tb321fu-*` | [Nothing1024/y700-gen3-macos](https://github.com/Nothing1024/y700-gen3-macos) |
| credential manager roots, two `patches/xnu-12377` files | [breezeczz/UniXNU-caihong](https://github.com/breezeczz/UniXNU-caihong) |
| direct display output, after | [kerrinz/UniXNU-zorn](https://github.com/kerrinz/UniXNU-zorn) |
| `package/bluetooth/qca` | see its `NOTICE.md` (GPL-2.0-only and APSL-2.0 parts) |
| `package/input/novatek` | see its `NOTICE` (Apache-2.0) |
| `package/video` | see its `UPSTREAM`: the TB710FU port (files that name BSD-2-Clause-Patent or GPL-2.0-only themselves), [UniXNU/QcomIris](https://github.com/UniXNU/QcomIris), Linux 7.3.3, UniXNU-baldur. **Links GPL-2.0-only code into the kernel** |
| ideas of `patches/ufs/0008`, new code | [UniXNU/ShengUfs](https://github.com/UniXNU/ShengUfs) (BSD-2-Clause-Patent) |
| shape of `package/power/Tb321fuMemory.cpp`, light rules in `package/input` | UniXNU-baldur (BSD-2-Clause-Patent) |
| table arithmetic `lab/split.py` needs | [CharlesGool/tb321fu-android-armada-dualboot](https://github.com/CharlesGool/tb321fu-android-armada-dualboot) (MIT, not included) |

**Before publishing:** the TB710FU repository has no licence file at its root. Many of its files name a licence themselves, others,
above all in `drivers/Ath12kWifi`, do not. `STATUS.md`, from before this work, asks not to copy from it for that reason. Ask its author, or leave those folders out.

## What is not here, and must not be added

Apple's system files, any image with Apple's kernel, firmware from the tablet (`proprietary-files.txt` says which files are needed and
`docs/EXTRACT-STOCK.md` how to take them from your own), the tablet's chip id, sensor and calibration files, partition dumps, account
files. Images from `lab/stage.sh` and `lab/dual.sh` hold several of these: **never share an image**.
