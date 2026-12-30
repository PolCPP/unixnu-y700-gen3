# State and open questions

As of **2026-12-30**. For each part see [../WHAT-WORKS.md](../WHAT-WORKS.md); this page is about versions and what is left.

## Versions

**Installed on 2026-12-30: image `ee9c4e47`, the code in this repository.** New in it: the Wi-Fi thread rests again, a press of the power button is kept until the screen is on, ray tracing in software with nearly everything but curves (still off for apps), and shorter waits for small graphics jobs.

| | Installed (2026-12-30 22:01) | The one before (2026-12-30 16:44) |
|---|---|---|
| Image | `ee9c4e47`, kernel `11e2165f` | `505c2367`, kernel `03ed959e25ff68ec` |
| Source | the commit that brought `patches/nativemetal/0018-xr10-client-fallback.patch` | commit `dd0951f` |
| New | the cure of the busy core; the power button's wish for the screen and `kern.tb321fu_wakes`; graphics patches `0010` to `0016`; Photos shows large pictures (`0018`, pull request 3) | graphics restart, ray tracing in software |
| Checked | from memory, 2026-12-30: macOS and its desktop; 45 s of deep sleep, ended by the timer; the Wi-Fi thread for 21 minutes, at most 27,127 passes in 30 s (30,000 is the most that a 1 ms wait allows); ray tracing: `early` 112 checks, `draw` 25, `obj` 77, `sem` 271,295 rays, `levels` 61, `motion` 74, all 0 wrong; Photos with a test picture, 8 of 8 colours exact, and its editor; `tests/gpu/xr10-client-probe.m`; speed: 19 figures within 1.4 % of `505c2367`. Android, from memory with the twin image that has the same contents and starts Android by default: starts twice, charges, Wi-Fi, no crashes. Then written: macOS started from the storage, and there `early`, `draw`, `obj`, `rttest`, `motion -quick` and the XR10 probe again, 0 wrong. **Not done yet:** choosing Android in the menu of the written image | from memory: macOS and its desktop; the graphics restarted 3 of 3 times with nothing to do and 6 of 6 times after a job that was too long; then 45 s of deep sleep after the camera was used; speed: all 24 figures of `33434709` reached within 1.5 % or better (medians of three); `tests/gpu/all.sh`: the same 13 clean and the same 5 with differences as before; Android: starts, charges, no crashes. Then written: Android and macOS started from the storage |
| Known faults | the open problems below | **one core busy for up to an hour** after a neighbour's AirDrop frame, as in every version since 2026-12-28; a press of the power button could be lost on the way into or out of sleep |

The only real press so far with the new rules for the button, after 1837 s of deep sleep, was made with image `68bf4c5a` (2026-12-30): that image had the rules, but not yet the counters by the minute. There the busy core was found, too.

**Anyone still on `9ecf03b7` or older: restart after using the camera and before the tablet sleeps.** Why, and the cure: [sleep.md](sleep.md#the-camera-left-on).

The parts of `33434709` were tried one after the other on 2026-12-30, each image started from memory and holding what the ones before had (except `387e22d3`, whose extra patch was taken out again):

| Image | What was tried with it |
|---|---|
| `10abc15e` | charge limit and passthrough |
| `20b2facf` | AirDrop to a Mac without a block ack session; the start menu across, but upside down |
| `0771f520` | listening on channel 6; the driver switches the camera off when its program was killed |
| `ac4107d6` | the login screen's turning; deep sleep with Photo Booth open |
| `d2304456` | AirDrop frames with spare bytes. The Wi-Fi chip crashed by itself during a transfer |
| `6bdd7953` | a waiting frame opens the fast link: tablet to Mac 5 of 5 |
| `93fe496f` | the way back after a chip crash, first half: Mac to tablet 10 of 10; the plug icon's switches |
| `2bdd77e3` | the way back with Wi-Fi switched off meanwhile: 6 of 6; Mac to tablet 9 of 9 |
| `0b3a3662` | macOS's own charge limit and Maximum Capacity; deep sleep with Photo Booth open again |
| `11ea9ef5` | AirDrop, a short check: Mac to tablet 2 of 2, tablet to Mac the question 2 of 2 times, one file taken there and right |
| `9580b825` | deep sleep after camera use; Android started from memory |
| `2453a2e3` | menu, logo and bar the right way up; deep sleep after camera use; Android during a charge pause |
| `387e22d3` | **bad:** no desktop after the login, see [lessons.md](lessons.md#kernel) |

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

- graphics restart: a real hang (a shader without end, or one that faults), and the way by force, when the graphics' controller does not answer (`set gpurest 161`)
- ray tracing in a real app: none is told that it is there. The speed of nested levels and of motion was not measured
- power button: pressed together with Volume Down, very short taps, both by hand. A sleep ended by a real press with the newest image
- USB: the other socket, the plug turned round, plugging in a second time, a hub, a keyboard, an accessory after a start from the storage
- deep sleep: a Bluetooth keyboard after it, macOS's own scheduled wakes, a whole night without the cable (4 h was good)
- the PIN screen when sound plays while the desktop is locked
- AirDrop: an iPhone, two tablets
- the battery cost of the connections an idle Mac keeps open to the tablet for AirDrop, about 5 small frames a second
- charge limit: taking the plug out and in during a pause
- rear camera: whether its automatic focus is good (the lens moves, the pictures were not judged), good light, the other three positions, Photo Booth with two cameras
- login screen: turning by hand before anybody logs in. Lying flat it came up in the position of the last session
- FaceTime with the camera
- a power cut while writing; the picture at 180 degrees; running with the charger out and a nearly empty battery
- battery gain of `debug.tb321fu_cpu=2` (it costs speed, so it stays off); video level 6 for Safari
- changing the account's password
- speed of display sizes other than 1280x800
- any other TB321FU than one with 12 GB and 256 GB

## Open problems, by use

1. **Battery use of the deep sleep is known only roughly:** about 1.3 % an hour (96 to 90 % in about 4.5 h, cable out, 2026-12-28; before 7.6 %). It comes from whole percents. A figure from the gauge needs a start from memory, since the installed version gives no console afterwards.
2. **The chip's main supplies stay on in sleep.** The last step froze the tablet beyond the watchdog. Only with somebody at the buttons: [sleep.md](sleep.md#11-open).
3. **AirDrop, what is left.** Both directions work (numbers in [WHAT-WORKS](../WHAT-WORKS.md), causes in [lessons.md](lessons.md#airdrop)). Once in six sends a Mac did not find the tablet: it asked five times for our address and heard no answer. Code that repeats macOS's answer is in the driver, but **switched off, because it never ran on the tablet**: first it looked for the wrong form of AirDrop's name, and with that repaired it still never began, reason not known (`airdrop 78` switches it on). Transfers to the tablet still differ a lot, 0.5 to 11.7 s for 10 MB, cause unknown. One transfer to the tablet once stopped after about 4 MB, its frames acknowledged by the chip but not seen by the driver; not seen again since.
4. **Memory delay** is 182 ns, in Android 101 ns. Cause unknown.
5. **Rear camera**: runs as a second webcam since 2026-12-29, upright and with natural colours by eye in weak light (2026-12-30), though there is no colour matrix yet. The focus motor is driven since 2026-12-30: the lens moves and an automatic focus is on, but **nobody has judged yet whether near things are sharp**. It needs a `[rear lens]` part in the settings, see [../../apps/README.md](../../apps/README.md).
6. **Not translated for graphics**: mesh shaders, tessellation and more, see WHAT-WORKS. **Ray tracing** works in our tests: software, off for apps. Missing: curves (written, not ready), intersection function buffers, direct access to intersection results, rays from indirect command buffers, Metal 4. An error can land on a neighbour of the command buffer that caused it. The chip's own ray instruction is not used; it is planned as a later experiment.
   **A long graphics job still stops the picture** until it is done or, after 1 to 1.5 s, thrown away: the graphics cannot interrupt a job. The program is not told that its job was lost.
7. **Chip grade**: the driver should read the feature code and leave out 903 MHz on a chip of grade 1.
8. **A build that others can repeat**: the package workflow leaves out the patches applied by hand, and the lab scripts are made for one Mac.
9. **An installed app's Control Center button does not start**; other extensions of installed apps are probably hit as well (not tried). System and Data are no volume group here, so LaunchServices files installed apps under
   `/System/Volumes/Data/Applications`, and `runningboardd` finds no record for them: error -10814, "Hostless extension failed validation", "Client not authorized". Apple's own, on the
   system volume, start. The OPPO Pad Mini project joins the two volumes (its patches 0022 and 0030, about 1700 lines, which also renumber files); not taken over, not tried.
10. **Falling asleep slowly because of a Wi-Fi scan: cured, seen in few sleeps.** Before, 3 of 28 sleeps were slow, one took 15.8 s. A scan asked for while the radio goes down was kept until the wake. Now it is answered after 250 ms with the networks already known, and the real scan follows at the wake. In two sessions with the new code (3 sleeps) this happened each time, and the way down took 6.2 to 6.6 s. Keep watching it.
11. **A charge limit is not watched during sleep.** A tablet that falls asleep below its limit, or is plugged in while asleep, charges past the limit until it wakes. A pause that already holds stays through the sleep. The battery's processor would have to be asked during the sleep, or the tablet woken for it.
12. **After a pause the charger once gave too little.** At 81 %, held by the limit, the port delivered only about 1.3 W for 3 minutes, and the battery fed the rest of the tablet. Seen once (image `0b3a3662`), it did not come again when we tried to provoke it. Cause unknown; a safety net for it is not in this version. Do not confuse it with a weak port: a computer's port gives about 6 W, and under heavy load the battery then has to help, paused or not.
13. **The Wi-Fi chip's firmware can crash.** Seen once by itself, during a transfer from a Mac. The driver now brings it back, which took 19 to 39 s in six tries. Why it crashed is not known; the driver avoids the two things that came just before (a scan while the fast link is up, and holding the radio while the home network's beacons are missing).
14. **Two notices "App Background Activity" at each start**, from the two halves of Turn Screen. Only cosmetic. A single root job in their place is written, but not in this version.

## Public since 2026-12-26

- The TB710FU port's owner confirmed BSD-2-Clause-Patent for its board files on 2026-12-27. Still open: `drivers/Ath12kWifi` comes from UniXNU/Ath12kWifi, which has no licence file ([../SOURCES.md](../SOURCES.md)).
- Everything pushed here is public at once, history included. Search for private data before each push.

## Refreshing this repository from the lab

The author's copy script fills this repository from working folders and overwrites `README.md` and `porting.toml` with the older ones from there. After it ran, take these back
from git: `git checkout -- README.md porting.toml`, and compare `patches/unixnu`. In `lab/args.sh` and
`scripts/check-tb321fu-payload.py` only the mention of `docs/PORT-REFERENCE.md` differs. Look for home network addresses in `lab/` afterwards.
