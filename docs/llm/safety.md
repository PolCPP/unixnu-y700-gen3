# Safety rules

The owner of a tablet can lose it for good through one wrong write. These rules apply to every session.

## Never

| Never | Because |
|---|---|
| write `persist`, `fsg`, `modemst1`, `modemst2` | radio and sensor data made for this one tablet; no copy exists elsewhere |
| write `devinfo`, `frp`, `misc` | lock state, factory reset protection, bootloader notes |
| write or activate slot b | slot a is the only one this port was tried on |
| lock the bootloader | with changed partitions the tablet may refuse to start at all |
| write from a script whose numbers you have not compared with this tablet | `lab/repartition.py`, `lab/write-root.sh`, `lab/split.py`, `lab/crashlog.sh` hold the numbers of one tablet |
| use a flash package or programmer of another model in EDL mode | it can overwrite partitions |
| **send property `0x18` to the battery's processor** (operation 0x31 or any other) | it writes a charge limit into the power chip's **permanent** memory. This project never sent it and does not know how to take it back. The charge limit here uses only property `0x1c` (0 pause, 1 charge), which the charger's firmware keeps only in its working memory; `tb321fu_battery_may_send` in `package/power/Tb321fuBatteryGet.h` lets no other setting through. Do not widen that gate |
| probe the camera's I2C buses with writes | calibration memories sit at 0x50 and 0x58 |
| read unknown register ranges in bulk | several ranges stall or reset the tablet at once |
| let the main supplies go in a sleep with the memory at rest (`set supply` 4, 8, 16) while nobody is at the tablet | it did not come back and the watchdog did not restart it; only the buttons helped |
| raise a voltage, a temperature limit or the speaker limit on your own | hardware damage |

## Needs the owner's yes, each time

- any `fastboot flash`, any write from TWRP, any change of the partition table
- the first start of a stage whose name ends in `-first`: it empties macOS's data
- installing the start menu (`lab/install-menu.sh install`)
- restarting the tablet, or putting it to sleep, while someone uses it
- recording with the microphones or cameras. Prefer tests that give numbers only, and delete recordings after use
- typing or clicking on the tablet when you have not looked at what is in front
- sleep tests of new settings: a failed one ends in a hard restart, and what was not saved is lost
- a graphics job of more than about a second (`LONGJOB_LONG=1`), `set gpurest 160` or `161`: the graphics may be lost until a restart. Up to `33434709` a long job always ends that way; `161` was never tried
- new kinds of tests, even if you expect them to be harmless

A yes to one step is no yes to the next.

## Never in the repository, an issue or a log you share

- images from `lab/stage.sh` and `lab/dual.sh`: they hold the chip id, Apple's kernel and firmware
- anything of Apple's: system files, the IPSW, extracted drivers
- files named in `proprietary-files.txt`
- **the camera sensors' settings lists, the sensor registry and calibration.** Look for long register tables: a list copied into a source file is still Lenovo's
- the unique chip id, serial numbers, hardware addresses, network names, account names, passwords, keys
- partition dumps, also "only" the partition table

Before each push, search **all new commits**, not only the last state: what was once committed stays in the history.

`UNIXNU_UNIQUE_CHIP_ID` is read from a file outside the repository. Never print it.

## Licences

- `tests/sleep/linux` holds GPL-2.0-only files too; nothing of it goes into the kernel.
- `package/video`, `package/camera`, `apps/webcam` and `package/power/Tb321fuSystemCache.cpp` hold GPL-2.0-only code. It is linked into the kernel, so a kernel image could not be shared even without the points above.
- `drivers/Ath12kWifi` comes from UniXNU/Ath12kWifi, which has no licence file, and nearly all its files name none. Do not copy it elsewhere before that is settled, and take it out if its authors ask. The TB710FU port's board files are BSD-2-Clause-Patent. See [../SOURCES.md](../SOURCES.md).
