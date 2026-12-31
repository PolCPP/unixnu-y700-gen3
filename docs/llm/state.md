# State and open questions

As of **2026-12-31**. For each part see [../WHAT-WORKS.md](../WHAT-WORKS.md); this page is about versions and what is left.

## Versions

**Newest: image `b8ed9ad1`, the code in this repository but for one thing.** Tried from memory on 2026-12-31, installed the same day at 15:34; the tablet starts it by itself. New in it: graphics patches `0026` to `0033`, the storage driver wakes waiting threads only when there are some (`patches/ufs/0008`), and the small cores are kept out of the work again after each deep sleep (`package/Display.cpp`). Two steps on the way, both only from memory: `769abdb9`, the same kernel with graphics patches up to `0031`; `52fe4a65`, earlier versions of `0026` and `0030`, no `0031`, nothing about the cores. Before them, installed on 2026-12-31 13:11: `45840513`.

**In the code, but not in that image, and not tried on a tablet:** the graphics' and the processor's clock threads get one wake for several kicks (pull request 4 by [ainexur68](https://github.com/ainexur68); `curveKick` and `curveWake` in `package/gpu/Gpu.cpp`, `kick` in `package/power/Tb321fuClocks.cpp`). The kick that turns the flag from 0 to 1 wakes the thread, the others only leave the flag set. Between the two the kicker cannot lose its core (`_disable_preemption`, added by us): otherwise all other kicks would do nothing until it runs again. Checked on a Mac only: both files compile with the kernel's settings, `tests/extras/wake-coalescing-test.py` passes, and a model of every order of steps with three kickers loses no wake. No gain was measured; with the everyday settings the processor's clock thread is parked, so that half does next to nothing there.

**Two of these are off in a build of your own until you ask for them:** the clock needs `CLOCK=1` when packing (`lab/args.sh`; all these images have it), the cover needs `kern.tb321fu_cover=3`, which Tablet Controls sets at login. Tablet Controls (`apps/tablet-controls`) is an app, not part of the image. Its source here is that of the build installed on 2026-12-31 13:38 (package `e9e5eb5a`), but for what its texts and test say about the keyboard's answers. The touch keyboard here is the build installed on 2026-12-31 13:37; it has not been checked on the tablet yet, because its permission has to be given again by hand.

|  | Newest (installed 2026-12-31 15:34) | The one before (installed 2026-12-31 13:11) |
|---|---|---|
| Image | `b8ed9ad1`, kernel `ac6d8c562dbcb623` | `45840513`, kernel `f535b8ef869cacb4` |
| Source | the commit that brought `patches/nativemetal/0033` | commit `7773c9b` |
| New | graphics patches `0026` (`bfloat`, barycentric coordinates, places in a pixel), `0027` (no false errors of finished jobs), `0028` (jump tables of the Rust code), `0029` and `0030` (indirect command buffers, off), `0031` and `0033` (structures chosen in the shader), `0032` (ranges of many commands); `patches/ufs/0008` with fewer wake-ups; the recommended cores set again after a deep sleep | the cover's magnet; the 24 MHz clock, on by `tb-clock=1`; ray tracing for chosen apps |
| Checked | **The image itself**, from memory, 2026-12-31: `as` plain 36, chosen 20, kept 18, tables 8, nested 10, sets 8; `icb` words 2, cpucall 1, first 1, shader 14, many 1, gpurange 6, range50k 14, range200k 14: all right; ray tracing in the tablet's own session 18 checks right; the whole graphics set as before, with the same five known differences; storage 86,000 to 91,800 small reads a second, `tests/crowd.c` 0 wrong, 0 failed; 45 s of deep sleep right after a use of the camera, awake after 45.1 s, memory at rest for 34.6 s, Wi-Fi back, no core 0 or 1 in the work afterwards. **Its kernel `ac6d8c562dbcb623`**: 45 s of deep sleep, awake after 45.1 s, memory at rest for 34.7 s, the Wi-Fi link back after 182 ms, nothing missing; the small cores out of the work before and after it, see below; storage, see [SPEED.md](../SPEED.md); `tests/crowd.c` 0 wrong, 0 failed; graphics speed within 1 %, except two figures of small jobs that vary from run to run in every version (1000 small dispatches in one encoder: 1,030 to 1,266 us in nine rounds, 1,029 to 1,245 in six rounds of the versions before; the middle is higher now, 1,221 against about 1,110, and it is not settled yet whether that is chance). **With `769abdb9`, the same kernel:** `small` bfloat 55, `icb` apart 2; ray tracing in the tablet's own session: answers 15, trace 2, mps 1, all right. **With `52fe4a65`** (kernel `be1cdd67f86fd879`), from memory: the clock right; the whole graphics set as before, with the same known differences; the general graphics speed: 24 figures within 1 % of the version before; storage, see [SPEED.md](../SPEED.md); 45 s of deep sleep right after the camera was used: memory at rest for 34.2 s, awake after 45.1 s, every part back; clock, storage and speed right after it. `small` bary 36 and places 18 checks right; `waits` 0 false errors in 180 jobs; `icb` compute 12, render 13 and errors 9 checks right. **From the tablet's own storage**, 2026-12-31 15:38: started by itself, Android marked the slot good before; clock 24 MHz, cover mode 3, Tablet Controls' check right; `tests/crowd.c` 0 wrong, 0 failed; `as` nested 10 and `icb` range50k 14 right; one core 1,015, eight threads 6,020 before and 5,985 after a sleep; 45 s of deep sleep after a use of the camera: awake after 45.1 s, memory at rest for 34.2 s, Wi-Fi link back after 180 ms, nothing missing, cores 0 and 1 without work afterwards, no core busy | **The image itself**, 2026-12-31. From memory: macOS, its desktop, the clock, the cover's setting after a restart, Tablet Controls. Written; Android with its twin image started once from memory; then macOS from the tablet's own storage: `clockcheck` 24.0 MHz, 0 of 200,000 readings outside, 0 traps, 300 programs; Swift's timers on time; Wi-Fi; `kern.tb321fu_cover` 3 after the login; general speed: 22 of 24 figures within 1 % of the version before, the other two within 2 % (small jobs swing more: an empty one is 100 to 135 µs, 1000 dispatches 8 % sooner); 45 s of deep sleep right after the camera was used, ended by the timer, memory at rest for 34.9 s, Wi-Fi back, no core busy afterwards. **Its parts, from memory the same day:** the same kernel: sleep and wake by a magnet, by hand, the sound, video and full memory tests in [WHAT-WORKS](../WHAT-WORKS.md#the-clock); the same graphics driver: ray tracing for one app, 19 checks, 0 wrong. **Not done:** choosing Android in the menu of the written image; the magnet with a start from the storage |
| Known faults | the open problems below; [seen once](#seen-once) | the open problems below; finished graphics jobs reported as failed (`0027`); [seen once](#seen-once) |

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

2026-12-31. [Variant inventory](../VARIANT.md) checks host files only. Run on saved files of one 16/512 tablet (by its owner, before and after the split) and of one 12/256 tablet (as delivered and after both splits).

## Built, but never seen at work

- 2027-01-01: macOS runtime ABI batch compiled and prelinked; six host source-fragment regressions passed. The fixed owner-compatible RAM test passed the previous signed Block descriptor fault, reached WindowServer and associated Wi-Fi; later stopped at the test-only volatile Data store guard. Complete daily-use operation remains unverified.

- `consoleCare()` in `package/usb/Tb321fuUsbWake.cpp`: restarts the USB console by itself. The same steps by hand worked.
- Automatic brightness together with the new slider curve.
- Finding a nearer access point (`nw_mainline_link_check`): needs someone to walk around.
- `package/power/Tb321fuBatteryTime.h` (time left on the battery): code and test only, not connected.

## Seen once

Both on 2026-12-31, cause not known, with image `45840513` or its parts:

- black stripes across the wallpaper in one picture right after the login, gone seconds later; not in 147 other pictures, no graphics fault in the log, not brought back by restarting the wallpaper program five times
- a steady touch that nobody made, 3 s after the screen went dark, while the tablet was plugged into a MacBook that ran on its battery; it woke the tablet at once. It stopped within seconds of plugging the MacBook in. That the MacBook's supply was the cause is a guess

## Not a slowdown: eight threads before and after a sleep

The calculation test with eight threads (`tests/speed.c`) gives about 6,000 before a deep sleep and about 6,280 after one. We first took that for a slowdown of a new version: its 5,685 to 5,906 in three runs came from before a sleep, the 6,282 to 6,307 of the version before it from after one. With `tb321fu-fast-cores=1` the work is to stay on cores 2 to 7.
While the tablet falls asleep, core 0 is the last one running and becomes the scheduler's last resort; afterwards it stayed usable. It then joins in with about a quarter of a fast core's speed. That lifts the sum of eight threads a little, but any single thread can end up on the slow core.
Now the recommended cores are set again after each deep sleep, and that works (kernel `ac6d8c562dbcb623`, after 45 s of deep sleep): `kern.sched_recommended_cores` is 252, core 0 has 0 % of the work (81 % before the change), one core gives 1,014, eight threads 5,956 to 6,010, against 5,963 to 6,018 before the sleep. Why the small cores stay out although they add to the sum: [SPEED.md](../SPEED.md#the-two-small-cores). **When you compare two versions, compare both before a sleep, or both after one.**
In the same runs one core alone gave 922 to 991 against 1,000 to 1,015. That was macOS, busy after the login: once it is calm, one core gives 1,005 to 1,016 in every version, before and after a sleep.

## Not tried

- graphics restart: a real hang (a shader without end, or one that faults), and the way by force, when the graphics' controller does not answer (`set gpurest 161`)
- **ray tracing in a second real app.** The first, GravityMark 1.89, runs but draws wrong, see problem 6. Our test app `apps/raytracing/test`: 19 checks with `45840513`, 18 with `769abdb9` and with `b8ed9ad1` (without the long frames), 0 wrong. The speed of nested levels, of motion and of curves was not measured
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
- Tablet Controls: the touchpad plugin beside a day of ordinary use
- the touch keyboard's new build on the tablet (split keyboard, touches in the gap): installed, not checked yet. Its permission must be given again by hand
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
6. **Not translated for graphics**: mesh shaders, tessellation and image blocks, see WHAT-WORKS. **Indirect command buffers** are off (`NATIVE_METAL_INDIRECT_COMMANDS=1`): right in our tests, encoded by the processor and by a shader. **Known fault: GravityMark 1.89 draws wrong with ray tracing** (50,000 asteroids, 1200x700): too bright, letters missing, less than 1 picture a second. One job touched an invalid address and was cut off by the driver's recovery, which had the graphics running again after 6 ms. Being worked on. Its normal mode runs and looks right, about 5 pictures a second. It needs `NATIVE_METAL_INDIRECT_COMMANDS=1` and a place on the ray tracing list. **Functions that should run once per sample** run once per pixel. **Ray tracing** works in our tests; it is off for all apps but those the user chooses. Compute functions use the chip's own ray instruction, about 2 times as fast as software over all our test scenes and 3.5 times in the one with 100,000 triangles ([ray-hardware.md](ray-hardware.md)). In software: motion, curves, vertex and fragment functions. Missing: intersection function buffers, direct access to intersection results, rays from indirect command buffers, Metal 4. An error can land on a neighbour of the command buffer that caused it.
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
14. **Notices "App Background Activity"** after some starts: two from Turn Screen, three or four with Tablet Controls (its parts and `login-turn`). None after a start without a new installation (2026-12-31 14:09), so they seem to follow a newly installed program. Only cosmetic.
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
