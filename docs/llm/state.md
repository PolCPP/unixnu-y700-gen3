# State and open questions

As of **2026-12-31**. For each part see [../WHAT-WORKS.md](../WHAT-WORKS.md); this page is about versions and what is left.

## Versions

**Installed on 2026-12-31 13:11: image `45840513`, the code in this repository.** New in it: sleep and wake with a magnet (`Tb321fuCover.cpp`, `Tb321fuCoverLogic.h`, `Touch.cpp`, `Tb321fuSensors.cpp`), the clock at 24 MHz (`tb321fu-timebase-lasting`, `tb321fu-timebase-switch`), and ray tracing for chosen apps (`patches/nativemetal/0025`).

**Two of these are off in a build of your own until you ask for them:** the clock needs `CLOCK=1` when packing (`lab/args.sh`; the installed image has it), the cover needs `kern.tb321fu_cover=3`, which Tablet Controls sets at login. Tablet Controls (`apps/tablet-controls`) is an app, not part of the image. The tablet has a newer build of it, with a page for plugins; its source follows.

|  | Installed (2026-12-31 13:11) | The one before (2026-12-31 05:17) |
|---|---|---|
| Image | `45840513`, kernel `f535b8ef869cacb4` | `6074f619`, kernel `985a591cde93538c` |
| Source | the commit that brought `patches/nativemetal/0025` | commit `f44a7e0` |
| New | the cover's magnet; the 24 MHz clock, on by `tb-clock=1`; ray tracing for chosen apps | graphics patches `0021` to `0024` (the ray instruction); `GpuCurve.h` and `tb321fu-game-mode` (speed at rest and in games); the graphics' bus limits written again after a deep sleep (`Gpu.cpp`, `restRoad`); `debug.tb321fu_trace`, `glide`, `beat` and `warm` (smoothness) |
| Checked | **The image itself**, 2026-12-31. From memory: macOS, its desktop, the clock, the cover's setting after a restart, Tablet Controls. Written; Android with its twin image started once from memory; then macOS from the tablet's own storage: `clockcheck` 24.0 MHz, 0 of 200,000 readings outside, 0 traps, 300 programs; Swift's timers on time; Wi-Fi; `kern.tb321fu_cover` 3 after the login; general speed: 22 of 24 figures within 1 % of the version before, the other two within 2 % (small jobs swing more: an empty one is 100 to 135 µs, 1000 dispatches 8 % sooner); 45 s of deep sleep right after the camera was used, ended by the timer, memory at rest for 34.9 s, Wi-Fi back, no core busy afterwards. **Its parts, from memory the same day:** the same kernel: sleep and wake by a magnet, by hand, the sound, video and full memory tests in [WHAT-WORKS](../WHAT-WORKS.md#the-clock); the same graphics driver: ray tracing for one app, 19 checks, 0 wrong. **Not done:** choosing Android in the menu of the written image; the magnet with a start from the storage | **The image itself**, 2026-12-31, from memory: ray tracing off `LACKS`, `early` 112 checks, 0 wrong, the XR10 probe, both refused services in 1 ms; 45 s of deep sleep after the camera was used, ended by the timer, no core busy afterwards; general speed before and after that sleep: 20 figures within 2 % of the version before, and the bus limits written again (`bus limits lost 5`); small jobs with the curve on and off, 8 pairs, no difference. Android with the twin image from memory before the installation and again after it: starts, Wi-Fi, no crashes. Then macOS from the tablet's own storage: the curve on by itself, `early`, `LACKS`, the XR10 probe and both services again, all right. **Not done:** a deep sleep with the written image after a start from the storage (the same image slept well from memory); choosing Android in its menu. Its parts, from memory on 2026-12-31. `9c4ca88a` (the same but for the bus limits): the same checks, and there the slower reading after a sleep was found. Image `ec71f3c5`, the one before `cf60bb6a` (patches up to `0022`, the curve): the curve at rest, while dragging and scrolling, 45 s of random changes under the load that used to freeze the tablet, its power. `cf60bb6a` (patches up to `0023`, the same kernel): `sem`, `obj`, `levels`, `motion`, `curves`, `draw`, `rttest` with the instruction for boxes, for boxes and triangles, and without it, 0 wrong; `both` 1,126,400 rays, none different, one job too slow; speed with the curve on and off, 24 figures within 1.4 %. `26e049b6` (kernel `c2893b15`, patches up to `0024`), without the variable: the first 18 scenes of `both` 90 checks, 0 wrong, `sem` 271,295 rays, 0 wrong, all 860 jobs by the chip, `obj` 74 checks, 0 wrong. `4ac3b291` (kernel `657ca682`, the same graphics driver): the recording of late pictures; scrolling with the curve against full speed (20 pairs), with curve and savers together (19), `beat` and `warm` (12 each); the first job after a rest; `kern.tb321fu_full`. On a computer: the curve's and the fingers' rules (`tests/extras/gpucurve-test.cpp`, `fingerbeat-test.cpp`), the panel's clock and that the recording, `beat` and `warm` act at all (`panelbeat-test.cpp`, `tests/latetrace.py`), which way rays go (`switch`, 22 values) |
| Known faults | the open problems below; [seen once](#seen-once) | the open problems below; no magnet, and Swift programs' timers late by a quarter of the time since the start |

Real presses with the new rules for the button, both after a deep sleep on 2026-12-30: one after 1837 s with image `68bf4c5a`, which had the rules but not yet the counters by the minute (there the busy core was found, too), and one after 1380 s with `ee9c4e47`, installed at the time, too short for the driver to see the button down: the screen was on after 222 ms.

**All versions up to `ee9c4e47`** (installed 2026-12-30 22:01, commit `a5be628`): macOS's power service hangs some time after the start, mostly within 30 to 90 minutes: `pmset -g batt` never returns, the battery display stands still. Restart, and update. Cause: [WHAT-WORKS](../WHAT-WORKS.md#faults-found-on-the-way-useful-for-other-ports).

`505c2367` (installed 2026-12-30 16:44, commit `dd0951f`) and all before it since 2026-12-28 can keep one core busy for up to an hour after a neighbour's AirDrop frame, and may lose a press of the power button on the way into or out of sleep.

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
- `package/power/Tb321fuBatteryTime.h` (time left on the battery): code and test only, not connected.

## Seen once

Both on 2026-12-31 with image `45840513` or its parts, cause not known:

- black stripes across the wallpaper in one picture right after the login, gone seconds later; not in 147 other pictures, no graphics fault in the log, not brought back by restarting the wallpaper program five times
- a steady touch that nobody made, 3 s after the screen went dark, while the tablet was plugged into a MacBook that ran on its battery; it woke the tablet at once. It stopped within seconds of plugging the MacBook in. That the MacBook's supply was the cause is a guess

## Not tried

- graphics restart: a real hang (a shader without end, or one that faults), and the way by force, when the graphics' controller does not answer (`set gpurest 161`)
- **ray tracing in a real app.** Since `0025` one can be chosen (`raytracing on NAME`). Our test app `apps/raytracing/test` on the tablet: 19 checks, 0 wrong. The speed of nested levels, of motion and of curves was not measured
- the ray instruction on an Adreno 750 whose unit is switched off by its fuse: our driver cannot see that, `NATIVE_METAL_RAY_HARDWARE=0` helps there
- **Game Mode with a real game.** Whether macOS switches it on by itself here is not known. To find out: start a game in full screen; `sysctl -n debug.tb321fu_curve_now` must say `full 1`
- the speed curve: with a Bluetooth keyboard or touchpad, on the battery alone with the cable out, and mode 3 (saving). By hand, scrolling and dragging were smooth (2026-12-31)
- even fingers (`beat 1`) and the warm core (`warm`) with a real finger; a script's finger found no gain in either
- scrolling after a rest longer than 4 s with the curve, measured with the 120 Hz finger; how often the graphics really were at 500 MHz in our 4 s rests was not recorded
- `cryptexd`'s stand-in beyond its answer: which parts of macOS ask it, and whether one of them now behaves differently
- power button: pressed together with Volume Down, by hand. A very short tap was right once, not more often tried
- USB: the other socket, the plug turned round, plugging in a second time, a hub, a keyboard, an accessory after a start from the storage
- deep sleep: a Bluetooth keyboard after it, macOS's own scheduled wakes, a whole night without the cable (4 h was good)
- the PIN screen when sound plays while the desktop is locked
- AirDrop: an iPhone, two tablets
- a real cover. A magnet works, by hand, several times. A cover whose magnet lies elsewhere may need another place
- the 24 MHz clock (`tb-clock=1`) with sound (50 s, muted, not listened to), video (all formats, compared picture by picture), full memory (5 GB swapped) and 45 s of deep sleep after the camera: right. Not tried: a call, a long film, a night asleep. Not followed up: VFX and Rosetta, which read the counter themselves ([WHAT-WORKS](../WHAT-WORKS.md#the-clock))
- Tablet Controls: the touchpad add-on (separate, off by default) beside a day of ordinary use
- the battery cost of the connections an idle Mac keeps open to the tablet for AirDrop, about 5 small frames a second
- charge limit: taking the plug out and in during a pause
- rear camera: good light, the other three positions
- login screen: turning by hand before anybody logs in. Lying flat it came up in the position of the last session
- FaceTime with the camera
- a power cut while writing; the picture at 180 degrees; running with the charger out and a nearly empty battery
- video level 6 for Safari
- changing the account's password
- speed of display sizes other than 1280x800
- any other TB321FU than one with 12 GB and 256 GB

## Open problems, by use

1. **Battery use of the deep sleep is known only roughly:** about 1.3 % an hour (96 to 90 % in about 4.5 h, cable out, 2026-12-28; before 7.6 %). It comes from whole percents. A figure from the gauge needs a start from memory, since the installed version gives no console afterwards.
2. **The chip's main supplies stay on in sleep.** The last step froze the tablet beyond the watchdog. Only with somebody at the buttons: [sleep.md](sleep.md#11-open).
3. **AirDrop, what is left.** Both directions work (numbers in [WHAT-WORKS](../WHAT-WORKS.md), causes in [lessons.md](lessons.md#airdrop)). Once in six sends a Mac did not find the tablet: it asked five times for our address and heard no answer. Code that repeats macOS's answer is in the driver, but **switched off, because it never ran on the tablet**: first it looked for the wrong form of AirDrop's name, and with that repaired it still never began, reason not known (`airdrop 78` switches it on). Transfers to the tablet still differ a lot, 0.5 to 11.7 s for 10 MB, cause unknown. One transfer to the tablet once stopped after about 4 MB, its frames acknowledged by the chip but not seen by the driver; not seen again since.
4. **Memory delay** is 182 ns, in Android 101 ns. Cause unknown.
5. **Rear camera**: runs as a second webcam since 2026-12-29, upright and with natural colours by eye in weak light (2026-12-30), though there is no colour matrix yet. The focus motor is driven since 2026-12-30: the automatic focus works, judged by eye in Photo Booth on 2026-12-31, where both cameras were used one after the other. It needs a `[rear lens]` part in the settings, see [../../apps/README.md](../../apps/README.md).
6. **Not translated for graphics**: mesh shaders, tessellation and more, see WHAT-WORKS. **Ray tracing** works in our tests; it is off for all apps but those the user chooses. Compute functions use the chip's own ray instruction, about 2 times as fast as software over all our test scenes and 3.5 times in the one with 100,000 triangles ([ray-hardware.md](ray-hardware.md)). In software: motion, curves, vertex and fragment functions. Missing: intersection function buffers, direct access to intersection results, rays from indirect command buffers, Metal 4. An error can land on a neighbour of the command buffer that caused it.
   **A long graphics job still stops the picture** until it is done or, after 1 to 1.5 s, thrown away: the graphics cannot interrupt a job. The program is not told that its job was lost.
7. **Chip grade**: the driver should read the feature code and leave out 903 MHz on a chip of grade 1.
8. **A build that others can repeat**: the package workflow leaves out the patches applied by hand, and the lab scripts are made for one Mac. Its trust cache step also stops at the moment: `check-tb321fu-payload.py` refuses the add-on it makes, because the check expects the lab's full set, each job with its program, and the workflow packs all jobs of `package/LaunchDaemons` without the programs for the account, Wi-Fi and the login screen (seen on 2026-12-30 by running the step on a Mac, with and without the newest changes).
9. **An installed app's Control Center button does not start**; other extensions of installed apps are probably hit as well (not tried). System and Data are no volume group here, so LaunchServices files installed apps under
   `/System/Volumes/Data/Applications`, and `runningboardd` finds no record for them: error -10814, "Hostless extension failed validation", "Client not authorized". Apple's own, on the
   system volume, start. The OPPO Pad Mini project joins the two volumes (its patches 0022 and 0030, about 1700 lines, which also renumber files); not taken over, not tried.
10. **Falling asleep slowly because of a Wi-Fi scan: cured, seen in few sleeps.** Before, 3 of 28 sleeps were slow, one took 15.8 s. A scan asked for while the radio goes down was kept until the wake. Now it is answered after 250 ms with the networks already known, and the real scan follows at the wake. In two sessions with the new code (3 sleeps) this happened each time, and the way down took 6.2 to 6.6 s. Keep watching it.
11. **A charge limit is not watched during sleep.** A tablet that falls asleep below its limit, or is plugged in while asleep, charges past the limit until it wakes. A pause that already holds stays through the sleep. The battery's processor would have to be asked during the sleep, or the tablet woken for it.
12. **After a pause the charger once gave too little.** At 81 %, held by the limit, the port delivered only about 1.3 W for 3 minutes, and the battery fed the rest of the tablet. Seen once (image `0b3a3662`), it did not come again when we tried to provoke it. Cause unknown; a safety net for it is not in this version. Do not confuse it with a weak port: a computer's port gives about 6 W, and under heavy load the battery then has to help, paused or not.
13. **The Wi-Fi chip's firmware can crash.** Seen once by itself, during a transfer from a Mac. The driver now brings it back, which took 19 to 39 s in six tries. Why it crashed is not known; the driver avoids the two things that came just before (a scan while the fast link is up, and holding the radio while the home network's beacons are missing).
14. **Notices "App Background Activity" at each start**: two from Turn Screen, three or four with Tablet Controls (its parts and `login-turn`). Only cosmetic.
15. **Where the power goes at rest.** With the desktop idle and the screen lit at 59 % the tablet takes 4.8 to 4.9 W from the port, the battery at rest (2026-12-31, `tests/power/consumers.py`). Known: the graphics 0.49 W, of which the curve saves 0.22 W; the backlight, full against half, 1.59 W. Not sure, because of the noise (0.08 to 0.1 W): memory, shared cache and cores following the work (`mem 2`, `rest 3`, `l3 1`, `cpu 2`) 0.13 W; they stay off, because `cpu 2` costs speed and the gain of the others is not sure (scrolling with them and the curve together: 2.9 % of the refreshes missed against 6.4 % without both, 19 pairs, p 0.16, so no difference seen); the backlight, half against lowest, about 0.1 W. Too small to be measured: the way AirDrop sends, and the two small cores. **Wi-Fi was not measured yet**, and for most of the rest no cause is known. Another project's port to the same tablet reports 3.4 W; at which brightness is not known. The cores enter their short rest 8,500 to 10,000 times a second, and for more than half of that no cause is known.
    **A speed curve for the processor was measured and not built** (2026-12-31). The old governor `cpu 2` against full speed, 8 pairs each: at rest 184 mW less (95 % range -25 to +393), with small pieces of work as for music 94 mW (-11 to +198), as for video 131 mW (-151 to +413), short work after a rest 230 mW (-141 to +602). On average about 0.16 W, but no single test shows a sure difference. The work took 21, 49 and 55 % longer. By calculation a better curve could not ask for much less at rest. So `cpu` stays 0.
16. **The graphics' core without power in calm is not included.** We built and tried it on 2026-12-31. Switching it off works (dark at rest, back in 0.32 ms, about 0.1 W saved, not sure), but afterwards the graphics' controller refuses the way down ("slumber refused"), and the graphics stay dead until a restart.

## Public since 2026-12-26

- The TB710FU port's owner confirmed BSD-2-Clause-Patent for its board files on 2026-12-27. Still open: `drivers/Ath12kWifi` comes from UniXNU/Ath12kWifi, which has no licence file ([../SOURCES.md](../SOURCES.md)).
- Everything pushed here is public at once, history included. Search for private data before each push.

## Refreshing this repository from the lab

The author's copy script fills this repository from working folders and overwrites `README.md` and `porting.toml` with the older ones from there. After it ran, take these back
from git: `git checkout -- README.md porting.toml`, and compare `patches/unixnu`. In `lab/args.sh` and
`scripts/check-tb321fu-payload.py` only the mention of `docs/PORT-REFERENCE.md` differs. Look for home network addresses in `lab/` afterwards.

### 2026-12-31 pending PR #4 (host only)
The CPU/GPU workers coalesce pending notifications, and UFS releases wake only actual waiters while preserving the existing quarantine path. The new source/host interleaving tests are in tests/extras/wake-coalescing-test.py. Not installed or measured on a tablet.
