# State and open questions

As of **2026-12-30**. For each part see [../WHAT-WORKS.md](../WHAT-WORKS.md); this page is about versions and what is left.

## Versions

**The source here is newer than the installed version.** It is the code of image `9ecf03b7`, started from memory on 2026-12-30: 10 of 10 files to the tablet, 28 deep sleeps with the cable in (one of 60 s, one of 300 s, the others 120 s; Wi-Fi and the USB console came back by themselves), the rear camera. It is not written to `boot_a`, because Android has to start from it first, and Android hung that day on a full battery, with Lenovo's own `boot_a` as well ([TROUBLESHOOTING](../TROUBLESHOOTING.md#android-hangs-with-a-full-battery)). The table describes what is installed.

| | Installed since 2026-12-29 12:17 | The one before (2026-12-28 09:36) |
|---|---|---|
| Source | the commit that brought `PortCare` in `package/usb/Tb321fuUsb.h` | commit `b4fa66d` |
| Checked | Android and macOS from memory, then written; then both from the storage through the menu. Deep sleep not repeated with it, its code is the same | macOS from the storage, Android from memory; sleeps up to 4 h without the cable |
| New | the USB port wakes for a computer and rests without one; before it: the menu shows at every start, the system's own disks are hidden | deep sleep, 120 Hz, microphones, front camera, AirDrop, USB 3 host, start screen, brighter slider, 903 MHz graphics with the shared cache, cure of the freeze, other display sizes, log of the start before |

**The USB console after a start from the storage works since 2026-12-29.** The bootloader hands the controller over with its power and clocks on, but the PHY in
reset and the PHY's reference clock (TCSR 0x118) off. The console's soft reset then never finishes, and `wake()` took "clocks on" for "awake" and skipped the PHY.
`PortCare` in `package/usb/Tb321fuUsb.h` decides once a second: wake for a source, rest 5 s after it is gone. `kern.tb321fu_usb=10` puts the port into the
bootloader's state, so that all of it can be tried after a start from memory. In a session from the storage never send `lab/remote.py stay` with a small number:
it sets the safety timer, and the tablet would restart then.

## Built, but never seen at work

- `consoleCare()` in `package/usb/Tb321fuUsbWake.cpp`: restarts the USB console by itself. The same steps by hand worked.
- Automatic brightness together with the new slider curve.
- Finding a nearer access point (`nw_mainline_link_check`): needs someone to walk around.
- Sleep by the cover's magnet: no cover was at hand.
- `package/power/Tb321fuBatteryTime.h` (time left on the battery): code and test only, not connected.

## Not tried

- USB: the other socket, the plug turned round, plugging in a second time, a hub, a keyboard, an accessory after a start from the storage
- deep sleep: a Bluetooth keyboard after it, macOS's own scheduled wakes, a whole night without the cable (4 h was good)
- the PIN screen when sound plays while the desktop is locked
- AirDrop: an iPhone, two tablets; checksums of the files the tablet received with the version of 2026-12-30
- the battery cost of the connections an idle Mac keeps open to the tablet for AirDrop, about 5 small frames a second
- Android started completely from the image `9ecf03b7`: its menu starts Android, which then hung on the full battery
- rear camera: good light, the other three positions, Photo Booth with two cameras
- FaceTime with the camera
- a power cut while writing; the picture at 180 degrees; running with the charger out and a nearly empty battery
- battery gain of `debug.tb321fu_cpu=2` (it costs speed, so it stays off); video level 6 for Safari
- changing the account's password
- speed of display sizes other than 1280x800
- any other TB321FU than one with 12 GB and 256 GB

## Open problems, by use

1. **Battery use of the deep sleep is known only roughly:** about 1.3 % an hour (96 to 90 % in about 4.5 h, cable out, 2026-12-28; before 7.6 %). It comes from whole percents. A figure from the gauge needs a start from memory, since the installed version gives no console afterwards.
2. **The chip's main supplies stay on in sleep.** The last step froze the tablet beyond the watchdog. Only with somebody at the buttons: [sleep.md](sleep.md#11-open).
3. **AirDrop from the tablet to a Mac is slow over AirDrop's own link:** about 0.8 MB/s (10 MB in 12.3 and 13.8 s, 2026-12-30; before the cures 0.3 MB/s). Each send had one pause of 3 to 5 s in which almost nothing left the tablet; that comes first. In good seconds about 1000 frames leave, the other way up to 7500 arrive. The other direction is good: 10 of 10 files of 10 MB in 0.5 to 2.8 s with image `9ecf03b7`. The older idea that AirDrop is bad "in the first minutes after a start" was wrong; the causes are in [lessons.md](lessons.md#airdrop). One transfer to the tablet once stopped after about 4 MB, its frames acknowledged by the chip but not seen by the driver; it was not seen again in the 23 sends since that were accepted.
4. **Memory delay** is 182 ns, in Android 101 ns. Cause unknown.
5. **Rear camera**: runs as a second webcam since 2026-12-29, upright and with natural colours by eye in weak light (2026-12-30), though there is no colour matrix yet. Nothing drives the focus motor, so near things are blurred.
6. **Not translated for graphics**: ray tracing, mesh shaders, tessellation and more, see WHAT-WORKS.
7. **Chip grade**: the driver should read the feature code and leave out 903 MHz on a chip of grade 1.
8. **A build that others can repeat**: the package workflow leaves out the patches applied by hand, and the lab scripts are made for one Mac.
9. **An installed app's Control Center button does not start**; other extensions of installed apps are probably hit as well (not tried). System and Data are no volume group here, so LaunchServices files installed apps under
   `/System/Volumes/Data/Applications`, and `runningboardd` finds no record for them: error -10814, "Hostless extension failed validation", "Client not authorized". Apple's own, on the
   system volume, start. The OPPO Pad Mini project joins the two volumes (its patches 0022 and 0030, about 1700 lines, which also renumber files); not taken over, not tried.
10. **Falling asleep took 15.8 s once** (2026-12-30): macOS waited for its "AirPort configd plug-in". Likely our Wi-Fi driver keeps a scan asked for while the radio goes down until the wake. Not proven, not fixed.

## Public since 2026-12-26

- The TB710FU port's owner confirmed BSD-2-Clause-Patent for its board files on 2026-12-27. Still open: `drivers/Ath12kWifi` comes from UniXNU/Ath12kWifi, which has no licence file ([../SOURCES.md](../SOURCES.md)).
- Everything pushed here is public at once, history included. Search for private data before each push.

## Refreshing this repository from the lab

The author's copy script fills this repository from working folders and overwrites `README.md` and `porting.toml` with the older ones from there. After it ran, take these back
from git: `git checkout -- README.md porting.toml`, and compare `patches/unixnu`. In `lab/args.sh` and
`scripts/check-tb321fu-payload.py` only the mention of `docs/PORT-REFERENCE.md` differs. Look for home network addresses in `lab/` afterwards.
