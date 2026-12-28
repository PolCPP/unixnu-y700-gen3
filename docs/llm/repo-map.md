# Repository map

## Top level

| Path | What |
|---|---|
| `board.toml` | the board: parts, patches, kernel arguments, memory, device tree, boot image, partitions |
| `upstream.toml` | commits of UniXNU, UEFI, NativeMetal and other sources |
| `feeds.toml`, `unixnu.lock` | further sources for UniXNU's fetch step |
| `porting.toml` | UniXNU's record of findings and evidence |
| `proprietary-files.txt` | files you must take from your own tablet |
| `local.toml.example` | paths of this computer; the copy `local.toml` is ignored by git |
| `STATUS.md` | old fact page (Chinese, 2026-12-14) |
| `.github/workflows` | `package.yml` (kernel, seeds, trust cache, driver), `userdata.yml` (system image), `porting-record.yml` (check of the record) |

## Code

| Path | What |
|---|---|
| `firmware/BootShim`, `firmware/overlay`, `firmware/patches` | what runs before macOS: shim, UEFI board package, DarwinBoot patches |
| `dts` | device trees, for one core and for all eight |
| `configs` | UniXNU's defconfig |
| `patches` | see [patches.md](patches.md) |
| `package` | the drivers built into the kernel |
| `package/BootLog.c`, `BootWatchdogPolicy.c`, `StorageSwitch.c`, `Tasks.c` | log to storage, safety timer, storage switches, scheduler helpers |
| `package/Display.cpp`, `CpuSpeed.h` | display start, core placement, temperature report |
| `package/account` | makes the first account once |
| `package/audio` | DSP start, sound graphs, amplifiers, microphones, motion and light sensor |
| `package/bluetooth` | serial driver, protocol, command shim; `qca` has its own licence |
| `package/camera` | the "bench": runs lists of register steps for a program |
| `package/gpu` | `Gpu.cpp` (power ladder, clocks), `GpuRest.h` (off for a sleep), `Metal.cpp` (Metal device) |
| `package/input` | touch, pointer, light sensor for macOS; `novatek` has its own licence |
| `package/LaunchDaemons` | jobs that go into the add-on |
| `package/power` | backlight, battery, buttons, clocks, cover, system cache, switches. Sleep: `Tb321fuSleep.cpp` (what ArmCpu calls), `Tb321fuChipSleep.h` (requests, counters), `Tb321fuNight.cpp` (memory, cache, graphics), `Tb321fuScreen*` (display), `Tb321fuSupply.h` and `Tb321fuUfsPark.h` (storage, supplies), `Tb321fuGraphicsOff.h`; tests only: `Tb321fuNap.h`, `Tb321fuRoadsEarly.h` |
| `package/usb` | host mode, USB 3, the change between console and host |
| `package/video` | Iris decoder; its origins in `UPSTREAM` |
| `package/wifi` | power, PCIe, Apple80211 side, AirDrop link |
| `drivers/Ath12kWifi` | the Wi-Fi driver itself, with its own tests and AGENTS.md |
| `hal` | the CoreAudio plug-in |
| `dualboot` | start menu and start screen |

## Tools

| Path | What |
|---|---|
| `scripts/build-*.py` | build steps, most of them called by UniXNU |
| `scripts/check-*.py` | checks of firmware, kernel, payload, seed, system image |
| `scripts/*-cases` | tests that run on a computer |
| `scripts/tb321fu-remote.py` | keyboard, pointer, touch and switches over the cable; `lab/remote.py` is the same tool |
| `scripts/pack-tb321fu-dualboot.py` | packs the start menu |
| `lab` | the scripts used day by day, for one Mac and one tablet, see `lab/README.md` |
| `tests` | tests that run on the tablet, see `tests/README.md` |
| `apps` | programs for the tablet's macOS, see `apps/README.md` |

## Names

- `Tb321fu*`: written for this tablet. `Tb710fu*`: from the port of a sibling tablet, with changes. `Sheng*`, `Pad*`, `Erhai*`, `Caihong*`: from other sibling ports.
- "Dead man" is the safety timer. "Addon" or `NGPUADD2` is the add-on file. `ngpu` is its folder on the tablet.
