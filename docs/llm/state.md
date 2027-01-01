# State and open questions

As of **2027-01-01**. For each part see [../WHAT-WORKS.md](../WHAT-WORKS.md); this page is about versions and what is left.

## Versions

**Newest: image `b1792d56`, kernel `3086bd69978ca440`, the code in this repository.** Tried from memory on 2027-01-01 from 03:33 on, installed 2027-01-01, 04:11; the tablet starts it by itself. New in it: graphics patches `0048` to `0096`, `patches/adreno740/0003`, Bluetooth's serial port set up anew after a deep sleep, the charge limit watched in a sleep, USB hubs and keyboards (never tried with real ones), no wait for the graphics when a dark wake goes back to sleep. Steps on the way, all started from memory only:

| Image | Graphics patches up to | What was tried with it |
|---|---|---|
| `b86b38f1` | `0064` | the first round of the new tests. It found the old faults that `0065` to `0075` repair |
| `cec498be` | `0082` | the second round |
| `c93daeb0` (kernel `3086bd69978ca440`) | `0094` | all tests in the table below, 2027-01-01, 03:22 to 03:26. Dispatches encoded by the GPU and the mobile texture formats were still off and ran with their switches |

Before it, installed on 2026-12-31 in the evening: `0a8d2877`, kernel `95e708e74f4687fd`. Before that, 15:34: `b8ed9ad1`, and 13:11: `45840513` (commit `7773c9b`). What was checked of the last two stands in this page as of commit `b95efcc`.

**Seven kernel ABI patches used by image `b1792d56`**, contributed by [ainexur68](https://github.com/ainexur68) in pull request 7, are included in `patches/xnu-12377/series`:

- `erhai-libkern-signed-block-descriptors`
- `erhai-persona-pidinfo-audit-token`
- `erhai-k273-pipe2-retval-abi`
- `erhai-k273-pipe2-clofork`
- `erhai-bsd-darwin26-clofork-at-syscalls`
- `erhai-work-interval-macos-create2-priv`
- `erhai-work-interval-release-tg-disposal`

They were also tried without the rest of this image (2026-12-31, from memory): `7daa9418` with six of them, without persona, and `f0f4795d` with all seven, 13 and 14 of 16 answers as on a Mac, 4 before: [patches.md](patches.md#macos-runtime-abi-2027-01-01).

**A kernel built on Linux** passed the place where it had stopped before (`__Block_copy`) with these patches, on a 12/256 tablet of ainexur68, and reached WindowServer and Wi-Fi; its test-only disk in memory then ended the run. Daily use of such a build is not verified.

Tested with this image: 14 of 16 questions are answered as by Apple's kernel. The two others are a persona asked for with a wrong version, and the compositor's kind of work interval asked for without the right to it. 100 work intervals gave their thread groups back, 499 before and after. Nothing got slower: `F_SETFD` 284 ns against 281 with the installed version, a pipe 1,936 against 1,955. So everything below was measured with these seven in the kernel.

**What is new, on the tablet** (from memory, 2027-01-01. The graphics with `c93daeb0`, and again with `b1792d56` and no switch set: dispatches, patches, rays, ETC2 to ASTC, reading and writing, clear values, 3D levels, layers, and the tests of the older functions, with the same results. The charge limit and Bluetooth with test images of the same work, 2026-12-31 and 2027-01-01):

| Part | Result |
|---|---|
| tessellation; the same in indirect command buffers (`0082`, `0090`) | 48 of 48; 63 of 63 |
| once per sample | 28 of 28 |
| draws encoded by the GPU | 90 of 91. The one left asked whether they are off without the switch, which is no longer so. The test is corrected since (`off` now asks with the switch at 0 and has two checks) and not run again on the tablet |
| dispatches encoded by the GPU (`0081`, `0089`) | 53 of 53 |
| rays in indirect command buffers (`0080`); results in place and function buffers (`0078`, `0079`) | 22 of 22; 45 of 45 |
| ETC2, EAC, ASTC (`0077`) | 658 of 658, compared with an Apple M3 and with the same pixels uncompressed |
| raster order groups (`0049`) | 33 of 33 |
| image blocks in compute functions (`0050`) | 42 of 42 |
| tile functions, image blocks of fragment functions, with `NATIVE_METAL_TILE_SHADING=1` | 36 of 36, 6 of 6 |
| copies of all formats, among them RGB9E5 | 1,704 of 1,704 |
| a job that hangs | 3 of 3 end with the error. 2,327 to 2,381 jobs of a second program beside each: no error, no wrong number, longest wait 1,017 to 1,356 ms |
| many pictures with the new defaults, 1 and 2 for 45 s each | 140,590 and 140,407 pictures, all the same, memory steady at 51 and 47 MB |
| ordinary drawing with the three older defaults on and off | the same packets; the graphics' time within about 1 %, and 1.5 % in four runs with `b1792d56`. In an earlier test small dispatches took 6 % longer with indirect commands on, in the best of three. The processor's time scatters too much to say anything |
| what the driver was asked and still refuses | 4 of 28 questions about the device (archives and timestamps are off, formats 552 and 555), 1 of 53 vertex formats (55) |
| Bluetooth after a deep sleep | the chip answered after 1 to 4 ms in 14 of 14 sleeps; 5 of 5 in the first series |
| charge limit in a sleep | limit 91 %, 89 % in the battery: one look after 61 s, then a pause at 90.00 %. That look kept the tablet awake for 41 s, of which 28.8 s were a wait for graphics that were at rest already; without that wait a look took 11.6 s (one measurement) |
| deep sleep after the camera was used (`b1792d56`) | 45,135 ms, memory at rest for 34,433 ms; Wi-Fi back after 182 ms, Bluetooth after 4 ms, the graphics at the first try; no core busy afterwards, no hang, no fault |
| general graphics tests (`b1792d56`) | the same five known differences as before, nothing new; speed within 1 % in 24 figures |
| storage (`b1792d56`) | writing 1,500 to 1,920 MB/s, reading 3,150 to 3,330, 0 errors |
| smoothness (`b1792d56`) | 9 of 10 runs 1.1 to 3.8 % missed, one 26.5 %, see [WHAT-WORKS](../WHAT-WORKS.md#speed-at-rest-and-in-games) |
| from the tablet's own storage | 2027-01-01, from 04:13 on: starts by itself, Android started twice without a crash; `cpu` 1015 / 6018 (1016 / 6026 before); many threads on the storage: 2,876 reads a second, 0 wrong, 0 failed; the graphics' memory and arithmetic within 1.5 % of the reference; deep sleep after the camera: 45,137 ms, the memory at rest for 34,748 ms, Wi-Fi back after 182 ms, Bluetooth after 4 ms, no core busy afterwards, no hang |

**New since `b8ed9ad1`:** the graphics' and the processor's clock threads get one wake for several kicks (pull request 4 by [ainexur68](https://github.com/ainexur68); `curveKick` and `curveWake` in `package/gpu/Gpu.cpp`, `kick` in `package/power/Tb321fuClocks.cpp`). The kick that turns the flag from 0 to 1 wakes the thread, the others only leave the flag set. Between the two the kicker cannot lose its core (`_disable_preemption`, added by us): otherwise all other kicks would do nothing until it runs again. Measured on the tablet on 2026-12-31 with a test kernel that switches between the ways while it runs (before; processor; graphics; both; both with the guard), in mirrored order, three rounds after a start and three after 45 s of deep sleep, the rules written down before:
**in everyday use no real difference** in power at rest, copies, first graphics jobs after a pause or finger to thread (equal runs lie 2 to 60 % apart, depending on the value); such kicks are rare there. In a storm of 48,000 kicks `thread_wakeup` is called about 1,000 times for the graphics' thread instead of 48,000.
With all cores busy the longest wait from kick to thread was 0.04 ms before, 8.5 ms with one wake (one of 14,223), 0.03 ms with the guard; with 200 us of extra work between flag and wake 6.1 ms, 356 ms and 0.25 ms. **So never take the guard out.** The merged code itself, without the measuring, is in the kernel `95e708e74f4687fd`: its deep sleeps and the general tests were good; its own effect was not measured again. With the everyday settings the processor's clock thread is parked; it was measured with `cpu 2`.

**What `0a8d2877` brought, on the tablet** (2026-12-31, from memory): big buffers in 1.15 to 1.25 ms, before 203 to 204; pointers in variables 252 runs right, both kinds of memory through one variable 320; argument encoders 57 of 57; pictures with rays 15 of 15; calls between the cores on, off and with a lost call as they must be; deep sleep right after the camera 45,138 ms with the memory at rest for 34,615 ms; an empty graphics job 117 us, 175 before. The full table is in this page as of commit `b95efcc`.

**Two things are off in a build of your own until you ask for them:** the clock needs `CLOCK=1` when packing (`lab/args.sh`; all these images have it), the cover needs `kern.tb321fu_cover=3`, which Tablet Controls sets at login. Tablet Controls (`apps/tablet-controls`) is an app, not part of the image. Its source here is that of the Liquid Glass build of 2026-12-31 23:15. It runs on the tablet and was seen there. The touch keyboard here is the build installed on 2026-12-31 13:37; on the tablet it was checked lying down (it types, and the gap belongs to the window behind), not upright. Its permission had to be given again by hand.

|  | Newest (installed 2027-01-01, 04:11) | The one before (installed 2026-12-31, evening) |
|---|---|---|
| Image | `b1792d56`, kernel `3086bd69978ca440` | `0a8d2877`, kernel `95e708e74f4687fd` |
| Source | the commit that brought `patches/nativemetal/0096`, and the seven patches of pull request 7 | the commit that brought `patches/nativemetal/0047` |
| New | graphics patches `0048` to `0096`; programs are told of hung jobs (`adreno740/0003`); Bluetooth after a sleep; charge limit watched in a sleep; USB hubs and keyboards | graphics patches `0034` to `0047`; calls between the cores by SGI (`kern.tb321fu_ipi_auto`, off); one wake for several kicks of the clock threads; `tb-gfault` |
| Checked | the table above, from memory. From the tablet's own storage: the last line of that table | from memory and from the tablet's own storage: starts by itself, Android starts too, `cpu` 1016 / 6026, storage without errors, everyday deep sleep after the camera with the memory at rest for 34.3 of 45.1 s, no core busy after it |
| Known faults | the open problems below; [seen once](#seen-once) | the same, and those in [Repaired in this version](../WHAT-WORKS.md#repaired-in-this-version) |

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

- calls between the cores (`kern.tb321fu_ipi_auto=1`): days of use, and the plugin [Quicker core calls](../../apps/tablet-controls/addons/core-calls/README.md) on the tablet; only its test on a Mac ran, 12 made-up cases
- the new graphics functions (tessellation, functions once per sample, commands encoded by the GPU, tile shading, ASTC and the others) in a real app; the speed of functions once per sample
- what an app does with the error of a hung job, and what the window server would do (it is not told, `0094`)
- graphics restart: a shader that faults, and the way by force, when the graphics' controller does not answer (`set gpurest 161`)
- **ray tracing in a second real app.** The first, GravityMark 1.89, runs but is slow and hangs, see problem 6. Its picture has not been judged since `0033`. Our test app `apps/raytracing/test`: 19 checks with `45840513`, 18 with `769abdb9` and with `b8ed9ad1` (without the long frames), 0 wrong. The speed of nested levels, of motion and of curves was not measured
- the ray instruction on an Adreno 750 whose unit is switched off by its fuse: our driver cannot see that, `NATIVE_METAL_RAY_HARDWARE=0` helps there
- **Game Mode with a real game.** Whether macOS switches it on by itself here is not known. To find out: start a game in full screen; `sysctl -n debug.tb321fu_curve_now` must say `full 1`
- the speed curve: with a Bluetooth keyboard or touchpad, on the battery alone with the cable out, and mode 3 (saving). By hand, scrolling and dragging were smooth (2026-12-31)
- even fingers (`beat 1`) and the warm core (`warm`) with a real finger; a script's finger found no gain in either
- scrolling after a rest longer than 4 s with the curve, measured with the 120 Hz finger; how often the graphics really were at 500 MHz in our 4 s rests was not recorded
- `cryptexd`'s stand-in beyond its answer: which parts of macOS ask it, and whether one of them now behaves differently
- power button: pressed together with Volume Down, by hand. A very short tap was right once, not more often tried
- **USB hubs, keyboards, mice:** nothing of it was tried with a real device. Nor the second socket (`kern.tb321fu_usb_auto=2`), the plug turned round, plugging in a second time, an accessory after a start from the storage
- the charge limit in a sleep: a whole night, and mode 2 (`kern.tb321fu_charge_watch=2`), in which the battery's processor ends the sleep when a charger comes
- deep sleep: typing on a Bluetooth keyboard by hand right after it (the chip itself answers at once), macOS's own scheduled wakes, a whole night without the cable (4 h was good)
- the PIN screen when sound plays while the desktop is locked
- AirDrop: an iPhone, two tablets
- a real cover. A magnet works, by hand, several times. A cover whose magnet lies elsewhere may need another place
- the 24 MHz clock (`tb-clock=1`) with sound (50 s, muted, not listened to), video (all formats, compared picture by picture), full memory (5 GB swapped) and 45 s of deep sleep after the camera: right. Not tried: a call, a long film, a night asleep. Not followed up: VFX and Rosetta, which read the counter themselves ([WHAT-WORKS](../WHAT-WORKS.md#the-clock))
- Tablet Controls: the touchpad plugin beside a day of ordinary use
- the touch keyboard split and upright on the tablet (lying down it is checked)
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
6. **Graphics, what is left.** Missing: mesh shaders, the XR10 formats, vertex format 55, several layers of a depth texture with levels, Metal 4; tile shading is behind a switch. The list with the limits is in [WHAT-WORKS](../WHAT-WORKS.md#known-faults). Whether the chip could do mesh shaders is not known: Lenovo's driver offers none, and Mesa describes no packets or stage for them on this chip, only performance counters for the whole family.
   **GravityMark 1.89 hangs, with ray tracing and without** (50,000 asteroids, 1200x700; only run, never read), and the graphics recover by themselves. Without rays: in 2 of 8 runs of 45 to 60 s with the driver of `b1792d56` and diagnosis messages on, 2027-01-01, from about 40 s on in every picture, the same kind of job; no switch of ours decides it. The job that hangs is the drawing with encoded commands right after the ray jobs, stopped in piece 4 of 14, with the whole drawing pipeline busy. Cause not known. By the log of its ray jobs it makes less than 1 picture a second. `0047` ended its wrong writes (16 before, 0 after) and brought the longest ray job from 859 to 25 ms. **A second fault, in normal mode too:** one compute function over the whole screen reads from address 0 in each picture, 40 of 40 noted jobs. It is not the cause of the hangs. Suspected, not shown: the table of border colours, or places nobody filled; `NATIVE_METAL_BASES=1` and `2` are there to find out. Its normal mode runs and looks right, about 5 pictures a second; the picture with rays has not been judged since `0033`, when it was too bright and letters were missing. It needs a place on the ray tracing list.
   **Ray tracing** works in our tests and is off for all apps but those the user chooses. Compute functions use the chip's own ray instruction, about 2 times as fast as software over all our test scenes and 3.5 times in the one with 100,000 triangles ([ray-hardware.md](ray-hardware.md)). In software: motion, curves, vertex and fragment functions. An error can land on a neighbour of the command buffer that caused it.
   **A long graphics job still stops the picture** until it is done or, after 1 to 1.5 s, thrown away: the graphics cannot interrupt a job. The program is now told; the window server is not.
   **Patches with four samples are slow:** about 3.7 ms more for each pass of 1200x800, because such passes are not drawn in tiles. No quick cure is known.
7. **Chip grade**: the driver should read the feature code and leave out 903 MHz on a chip of grade 1.
8. **A build that others can repeat**: the package workflow leaves out the patches applied by hand, and the lab scripts are made for one Mac. Its trust cache step also stops at the moment: `check-tb321fu-payload.py` refuses the add-on it makes, because the check expects the lab's full set, each job with its program, and the workflow packs all jobs of `package/LaunchDaemons` without the programs for the account, Wi-Fi and the login screen (seen on 2026-12-30 by running the step on a Mac, with and without the newest changes).
9. **An installed app's Control Center button does not start**; other extensions of installed apps are probably hit as well (not tried). System and Data are no volume group here, so LaunchServices files installed apps under
   `/System/Volumes/Data/Applications`, and `runningboardd` finds no record for them: error -10814, "Hostless extension failed validation", "Client not authorized". Apple's own, on the
   system volume, start. The OPPO Pad Mini project joins the two volumes (its patches 0022 and 0030, about 1700 lines, which also renumber files); not taken over, not tried.
10. **Falling asleep slowly because of a Wi-Fi scan: cured, seen in few sleeps.** Before, 3 of 28 sleeps were slow, one took 15.8 s. A scan asked for while the radio goes down was kept until the wake. Now it is answered after 250 ms with the networks already known, and the real scan follows at the wake. In two sessions with the new code (3 sleeps) this happened each time, and the way down took 6.2 to 6.6 s. Keep watching it.
11. **The charge limit in a sleep has one gap.** It is watched since this version (`kern.tb321fu_charge_watch=1`): the tablet wakes dark for about 12 s, a few times while it charges. Plugged in while it is already asleep, it still charges past the limit until it wakes, unless the level was within 4 % of the limit when it fell asleep. Mode 2 is meant to close that and was never tried. The battery a look costs was not measured; our guess is 0.03 to 0.04 %.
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
