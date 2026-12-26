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
| probe the camera's I2C buses with writes | calibration memories sit at 0x50 and 0x58 |
| read unknown register ranges in bulk | several ranges stall or reset the tablet at once |
| raise a voltage, a temperature limit or the speaker limit on your own | hardware damage |

## Needs the owner's yes, each time

- any `fastboot flash`, any write from TWRP, any change of the partition table
- the first start of a stage whose name ends in `-first`: it empties macOS's data
- installing the start menu (`lab/install-menu.sh install`)
- restarting the tablet, or putting it to sleep, while someone uses it
- recording with the microphones or cameras. Prefer tests that give numbers only, and delete recordings after use
- typing or clicking on the tablet when you have not looked at what is in front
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

- `package/video`, `package/camera`, `apps/webcam` and `package/power/Tb321fuSystemCache.cpp` hold GPL-2.0-only code. It is linked into the kernel, so a kernel image could not be shared even without the points above.
- The TB710FU port has no licence file at its root, and many files in `drivers/Ath12kWifi` name none. They were published with credit but without a licence: do not copy them elsewhere without their author's permission, and take them out if the author asks. See [../SOURCES.md](../SOURCES.md).
