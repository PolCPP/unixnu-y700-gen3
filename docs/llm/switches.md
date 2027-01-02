# Switches

Four kinds: boot arguments (fixed for one start), sysctls (as root, on the tablet), cable switches (`lab/remote.py set NAME VALUE`, from the computer) and
environment variables of the graphics driver.

## Boot arguments

The everyday set is `A7dpu` in `lab/args.sh`, plus `uefi-watchdog=1 autoreset=... usb-console=1` from `board.toml`. Argument space is nearly full (1,000 of the kernel's 1,024 characters since `tb-curve=2`; `CLOCK=1` for `lab/args.sh` adds `tb-clock=1` and leaves out `initproc-trace=1`), so prefer a sysctl for something new.

### Start, safety, log

| Argument | Meaning |
|---|---|
| `uefi-watchdog=1` | the kernel takes over the safety timer from the firmware |
| `autoreset=N` | restart after N seconds (1 to 2400) unless extended (`kern.tb321fu_stay`) |
| `usb-console=1` | kernel messages on the USB cable |
| `tb321fu-remote=1` | keyboard, pointer and switches over the same cable |
| `sheng-log=1` | the log also goes to a window at the end of the partition |
| `tb321fu-plain=1` | leave all faster settings off. **First thing to try with an odd fault** |
| `initproc-trace=1`, `crash-trace=1` | print where launchd or another program died |
| `tb321fu-logstream=1` | macOS's own log on the console. It froze the login window here; for tests only |
| `-v` | start messages on the screen; they stay visible behind the desktop for some seconds |
| `deny-exec=PATH,...` | UniXNU's: programs the kernel refuses to start. Default: `/usr/libexec/mobileactivationd,/usr/libexec/cryptexd` |
| `exec-stand-in=PATH` | UniXNU's: the program that runs in their place, if it exists. Default: `/private/var/ngpu/bin/unixnu-absentd`, which our images have since 2026-12-31 (`31ccadb7`) |
| `tb-gfault=1` | for looking for faults: the graphics driver notes each wrong address with the number of the job and clears it; without it the chip keeps only the first. Up to 256, the same address at most 40 times for each program, with the part of the chip that asked and whether it read or wrote; printed in the report every 10 s |

### Storage

| Argument | Meaning |
|---|---|
| `native-ufs-probe=2, 7, 10, 11` | read-only tests of the storage (stages 5a to 5c) |
| `native-ufs-root=1 native-source-storage=1` | start from the partition |
| `sheng-data-persist=2` | keep the Data volume; stop the start when it cannot be opened |
| `data-reset=1` | **empties the Data volume.** Only in stages ending in `-first` |
| `ufsspin=N` | the longest a wait for the storage watches the controller before it sleeps, 0 to 1000 us, at most four decimal digits. Default 250. 60 is the old way, 0 never watches. Anything else is ignored and logged. Rarely needed: the sysctl does the same while the system runs |
| `apfs-boot-shim=1`, `gpu-addon=1` | unpack the add-on onto Data |

### Cores, memory, sleep

| Argument | Meaning |
|---|---|
| `smp=1 armcpu-spi-ipi=1 armcpu-self-ipi=1` | all eight cores |
| `tb321fu-fast-cores=1` | keep ordinary work off the two small cores; asked again after each deep sleep. Why: [SPEED.md](../SPEED.md#the-two-small-cores) |
| `tb321fu-prime=0..3` | 1: a busy thread moves to the fastest core; 3 (the default since 2026-12-28): the same, and the compositor lives there |
| `tb321fu-fast-cache=1` | shared L3 at its top speed |
| `memory-outside=1` | use only the memory the loader found, not the extra pieces from `board.toml` |
| `platform-sleep=0` | no system sleep |
| `tb-sleep=1` | deep sleep with the memory at rest, everyday since 2026-12-28; without it only the cores stop |
| `wifi-link-rest=0, 1, 2`, `qdss=1` | tests of the deep sleep, see [sleep.md](sleep.md#12-switches) |
| `platform-sleep-wake-after=N` | wake after N seconds, for tests |
| `tb-curve=0..3`, `tb-curve-low=2..12` | the graphics' speed curve from the start, see `curve` below. On in the everyday set (`tb-curve=2`) since 2026-12-31 05:17; the driver's own default is 0. Back: `tb-curve=0`, or `scripts/tb321fu-remote.py set curve 0` until the next start |
| `tb-clock=1` | the whole system counts at Apple's 24 MHz instead of the chip's 19.2 MHz. Without it every Swift `Task.sleep` comes late by a quarter of the time since the start, and CoreAudio reckons with a wrong clock. Short for `timebase-hz=24000000 timebase-user=1`, which win if given. In the installed image; not in the everyday set of `lab/args.sh`, add it with `CLOCK=1`. Back: leave it out. Tests: [WHAT-WORKS](../WHAT-WORKS.md#the-clock) |
| `tb-beat=1`, `tb-warm=1..50` | `beat` and `warm` below, from the start |

### Display and graphics

| Argument | Meaning |
|---|---|
| `offline-legacy-*`, `offline-mobile-graphics-load=1` | bring up macOS's display service; always together, see `DISP` in `lab/args.sh` |
| `dpu-scanout=0, 1, 2` | 1: read the display's state only; 2: show frames straight from memory |
| `vsync=60` or `120` | refresh rate told to macOS; the panel itself always runs at 120. Everyday 120 since 2026-12-28 (`RATE=120` for `lab/pack-metal.sh`) |
| `fb-half*` | the older way, copying frames; used when `dpu-scanout` is not 2 |
| `vmm-hide=NAME,...` | programs for which the kernel does not look like a virtual machine. `WindowServer` needs it for 8-bit frames |
| `tb321fu-gpu=1..10` | how far the graphics start goes; 10 is Metal |
| `tb321fu-gpu-level=1..11` | speed at the start: 8 is 680 MHz, 11 is 834 MHz |
| `tb321fu-gpu-slow=1` | slow graphics start, one readable step at a time |

### Devices

| Argument | Meaning |
|---|---|
| `tb321fu-touch=1..4`, `tb321fu-pointer=1`, `tb321fu-touch-screen=1` | touch chip up to step 4; pointer; real touch screen with several fingers |
| `adsp=1, 2` | audio DSP: 1 looks, 2 starts it. Battery, sound and sensors need it |
| `audio=1..4` | sound, step by step; 4 plays |
| `audio-cap=N` | speaker limit, dB below full (18). **Protects the speakers, do not lower it lightly** |
| `audio-capture=0` | no microphones |
| `tb321fu-motion=1` | motion sensor |
| `wifi=0..5` | Wi-Fi, step by step; 5 is the normal network. `log-wifi=1`: more in the log |
| `awdl=0` | no AirDrop link |
| `tb321fu-bluetooth=1` | Bluetooth |
| `bt_pcie_srs=2 bt-transport-override=3` | make `bluetoothd` use the standard's extended advertising; AirDrop needs it |
| `tb321fu-backlight=1, 3` | 1 only reads; 3 is the brightness service |
| `tb321fu-battery=1, 2` | 1 only reads and logs; 2 also tells macOS, and is needed for the charge limit |
| `tb-light=`, `tb-cover=` | as the sysctls `kern.tb321fu_light`, `kern.tb321fu_cover` |
| `tb-charge-watch=` | as the sysctl `kern.tb321fu_charge_watch` |
| `buttons=0` | no power and volume buttons |
| `aks=1 offline-key-events=1 acm_fastsim=1` | the password store |
| `aks-grace=-1` | wake without a password |

## Sysctls

| Name | Values |
|---|---|
| `kern.tb321fu_stay` | seconds until the safety restart; writing sets a new time |
| `kern.tb321fu_prev_log` | text: the last messages of the start before (root) |
| `kern.tb321fu_motion` | how the tablet is held: 0, 90, 180, 270, -1 unknown |
| `kern.tb321fu_lux`, `kern.tb321fu_light`, `kern.tb321fu_light_step` | thousandths of a lux; 0 off, 1 measure, 2 for macOS; percent of change that counts |
| `kern.tb321fu_cover`, `kern.tb321fu_cover_state` | 0 off, 1 watch, 2 interrupt, 3 sleep and wake; 1 is closed. Whoever is logged in may switch between 0 and 3, other values only root. Off after each start |
| `kern.tb321fu_wakes` | text, readable without root: counters of the power button and the last eight wakes, newest first, in UTC: what woke the tablet, whether the screen came on (`screen`) or not (`DARK`), how long it slept. `sysctl -n kern.tb321fu_wakes` |
| `kern.tb321fu_ipi_auto` | calls between the cores by SGI: 0 off (after every start; the plugin Quicker core calls sets 1 at login), 1 by itself after a test, also after each full wake; reads 2 after a lost call and then refuses 1 until the next start. Root or whoever is logged in. [How it works](../WHAT-WORKS.md#calls-between-the-cores) |
| `kern.tb321fu_ipi` | the same by hand, for tests: 0 shared interrupts (also ends `_auto`), 1 SGI (only after a passed test), 2 the test, 3 loses the next call on purpose, 4 and 5 statistics off and on. Same rights |
| `debug.tb321fu_ipi` | text: way, test, strikes, calls of each core; the last line, `auto`, counts for `_auto` since the start |
| `kern.tb321fu_charge_limit` | 0 none (default), 50 to 95: charging rests at that percentage and starts again 5 % below. This one and the next two may be set by root or by whoever is logged in at the screen. macOS's own limit is kept beside it, and the lower one counts |
| `kern.tb321fu_charge_bypass` | 0 (default), 1: passthrough, the charger feeds the tablet and the battery rests. Begins above 20 %, gives up at 15 % |
| `kern.tb321fu_charge_asleep` | 1 (default): a pause stays in a sleep, from 20 % up. 0: charging goes on in every sleep |
| `kern.tb321fu_charge_watch` | a limit that is not reached yet, in a sleep: 0 not watched, 1 (default) the tablet wakes dark for a look now and then while the charger is in, 2 also when a charger is plugged in (**never tried**). Does nothing without a limit |
| `kern.tb321fu_charge` | text: what holds charging and what the charger's switch says |
| `vm.shared_region_pager_slid_again` | counts reads of the shared system library that were interrupted and taken again; before the repair each could have ended a program with SIGBUS |
| `kern.tb321fu_usb` | 0 console, 1 look, 2 accessories, 3 wake, 4 wake with supplies, 5 host without a driver, 6 as 2 with the plug turned, 7 as 2 without USB 3, 8 console afresh, 9 console jammed (a test), 10 port at rest (a test) |
| `kern.tb321fu_usb_auto` | 0 off; 1 (default): the port turns to an accessory or a hub by itself (first socket), wakes for a computer and rests without a cable; 2: also the second socket, USB 2 only, and a new try when macOS shows no device, 3 at most. With 1 a real hub works; 2 was never tried with a real device |
| `kern.tb321fu_ufs` | 0 one at a time, 1 parallel reads, 2 parallel writes, each read back, 3 all parallel |
| `kern.tb321fu_ufs_check` | rounds of the read check |
| `kern.tb321fu_ufs_spin` | the longest a wait watches the controller before it sleeps, in us. Default 250. Above 60 the time depends on the size of the read and has limits, see [SPEED](../SPEED.md#waiting-for-the-storage). From 0 to 60 it holds for every command alike |
| `kern.tb321fu_ufs_stats` | counters. `sleeptries`: how often a wait went to sleep or tried to; one command can count several times. `hints`: 3 when the kernel can say how many threads want to run (1) and whether the screen is off (2). With anything else every wait watches for 60 us at most |
| `kern.tb321fu_video`, `kern.tb321fu_video_codecs`, `kern.tb321fu_video_verbose` | level 1 to 6 (5 everyday, 6 never tried); 1 H.264, 2 HEVC, 4 VP9, 8 AV1; more log |
| `hw.tb321fu_video` | text: state of the decoder |
| `debug.tb321fu_mem`, `_mem_rest`, `_mem_quick`, `_l3`, `_cpu` | clocks, see `package/power/Tb321fuClocks.h`; all 0 by default |
| `debug.tb321fu_clocks` | text: what the clock drivers ask for |
| `debug.tb321fu_curve` | the graphics' speed: 0 always 903 MHz, 1 the same but measured (the fair partner of every comparison), 2 slower at rest, 3 also slower for steady light pictures (for measuring only: it can cost a picture). On in the everyday set (`tb-curve=2`) since 2026-12-31 05:17; the driver's own default is 0 |
| `debug.tb321fu_curve_low` | the step for rest, 2 (310 MHz) to 12 (903); 5 is 500 MHz, the default |
| `debug.tb321fu_curve_now` | text: speed now, share of the time at each speed, how often it went up and why, how long a change took, `full 1` while full speed is asked for |
| `debug.tb321fu_curve_test` | 1 measures changes, 5 to 60: that many seconds of random changes. **Save everything first** |
| `kern.tb321fu_full` | full speed for so many seconds, 0 to 120, by root or whoever is logged in at the screen. It ends by itself, also with a sleep. Tried on the tablet: 500 MHz at rest, 903 at once and for the time asked, then back. Game Mode does the same for as long as a game has it; never tried with a real one |
| `debug.tb321fu_frames`, `debug.tb321fu_trace` | for `tests/display/late.c`: the last 128 pictures, and the moments between them. The second is written only for 5 s after each reading |

## Cable switches

`python3 lab/remote.py set NAME VALUE`. They need `tb321fu-remote=1`. The answer is a line on the console.

`remote.py glide N X Y X2 Y2 S R` is a swipe that the tablet's kernel moves by itself, R places a second; 120 is what the touch chip sends. `swipe` manages about 60.

| Name | Same as, or meaning |
|---|---|
| `touch` 0, 1 | 0: fingers move a pointer; 1: real touch screen |
| `slowtouch` 0, 1 | 1: read fingers every 8 ms as before |
| `fast`, `prime`, `early` | `tb321fu-fast-cores`, `tb321fu-prime` (0 to 3), retire frames early |
| `steady` | the display's beat above 60 Hz: 0 by itself, 1 always every second refresh, 2 never, 3 by itself with the limit of before `gopframebuffer/0010`. By itself it holds 60 for 5 to 60 s after uneven pictures, which spoils the next measurement: set 2 to compare |
| `deep`, `supply`, `buses`, `keep`, `alarm`, `screen`, `gpurest`, `order`, `night` | the deep sleep, see [sleep.md](sleep.md#12-switches) |
| `tasks` 1 | the report of the busiest programs at once |
| `frames` 1 | list the last frames, for `lab/frames.py` |
| `mem`, `rest`, `l3`, `quick`, `cpu` | the `debug.tb321fu_*` clocks |
| `curve` 0 to 3, `curvelow` 2 to 12, `full` 0 to 120 | `debug.tb321fu_curve`, `_curve_low`, `kern.tb321fu_full`. `curvelow` 101 measures changes, 105 to 160 are 5 to 60 s of random ones |
| `beat` 0, 1 | 1: a moving finger's places are handed on once per picture, evenly, 5 ms later. Off: in our test it was worse |
| `warm` 0 to 50 | the compositor's core is woken so many tenths of a millisecond before each picture, only while something moves. 0 is off, as after a start: no gain was seen. Its power was not measured |
| `mark` 0 to 255 | a number for the recording of `late.c` |
| `ipi` 0 to 5 | as `kern.tb321fu_ipi`; the answer is on the console: 0 done, -2 no passed test, -3 busy, -4 the test only while off, -5 nothing to lose while off, -6 a sleep came between |
| `light`, `cover`, `usb`, `ufs`, `ufscheck`, `ufsspin`, `video` | the sysctls above. `ufsspin` takes 0 to 255 here, because the value is one byte |
| `camera` 1 | open `/dev/tb321fu-camera` |
| `airdrop` 0..4 | AirDrop's data path; 4 (everyday) is the chip's own beside the Wi-Fi. Any value also prints how the link is doing |
| `airdrop` 40..43 | replies ahead of the other side's timetable: 40 never, 41 at once (everyday), 42 after 50 ms, 43 after 100 ms |
| `airdrop` 44, 45 | slots learned from acknowledgements, for sending: off, on (everyday). Its effect was not measured |
| `airdrop` 46, 47, 48 | block ack offers on the fast link: not heard, filter mode 8 (everyday), the old filter mode 1 |
| `airdrop` 50..54 | packets given to the chip at once on the fast link: no limit, 64, 128, 256 (53, everyday), 512 |
| `airdrop` 55, 56, 57 | rounds of listening for a Mac that is not heard: none, after 4 s (everyday), after 2 s |
| `airdrop` 58..61 | how a send begins: 58 as before, 59 always on channel 149 (5745 MHz), 60 without offers of our own, 61 both, only when somebody chooses a recipient on the tablet (everyday) |
| `airdrop` 62 | an experiment: as 61, and the peer without A-MPDU |
| `airdrop` 63, 64 | where it listens: the data channel, channel 6 (everyday) |
| `airdrop` 65, 66 | while a send window is open on the tablet the fast link opens for any connection (everyday), only for a load |
| `airdrop` 67, 68 | frames with one or two zero bytes behind the last piece: thrown away, taken (everyday) |
| `airdrop` 69, 70 | a waiting frame of ours opens the fast link while a send window is open: never, yes (everyday) |
| `airdrop` 71, 72 | channel 6 and the data channel take turns during a send window: no, yes (everyday) |
| `airdrop` 73, 74 | a scan of the home Wi-Fi: beside the fast link, only after it went down (everyday) |
| `airdrop` 75, 76 | when the home network's beacons are missing the fast link stays, pauses (everyday) |
| `airdrop` 77, 78 | our address: 77 told only by macOS (everyday), 78 its answer repeated while a Mac looks for us. 78 is off because it never began on the tablet, reason not known |
| `airdrop` 99 | **a test: crashes the Wi-Fi chip on purpose**, to try the way back |
| `limit` 0, 50..95 | as `kern.tb321fu_charge_limit` |
| `bypass` 0, 1; `asleep` 0, 1 | as `kern.tb321fu_charge_bypass` and `_asleep` |
| `watch` 0, 1, 2 | as `kern.tb321fu_charge_watch` |
| `btrest` 0, 1, 2 | Bluetooth's serial port in a deep sleep: 0 as before (its registers are only compared), 1 everyday: put to rest in order and set up anew after the wake, 2 a test that first asks whether the port still hears |
| `llcc` 0..15 | shared cache, add up: 1 cores, 2 graphics, 4 page walks, 8 late writes. 128 only reads |
| `llcc` 129, 130, 131 | memory network's queue order: read, right order, **131 brings the freeze back** |
| `gpu` 0..12 | graphics speed: 0 as at the start, 11 is 834 MHz, 12 is 903 MHz |
| `gpurest` 160, 161 | tests: the graphics started again as after a hang, with nothing to do. 160 the ordinary way (3 of 3 good), **161 by force, never tried** |

## What turns on by itself

About 40 s after a start, unless `tb321fu-plain=1` (`package/power/Tb321fuExtras.c`): fastest core 1 (unless it is 3 already), storage 3 (only if the read check passes), light 2,
video 5, `llcc` 15, camera door open, graphics 12, USB automatic. Charge limit and passthrough stay off until somebody switches them on; Tablet Controls, or the older plug icon, keeps the choice over restarts. The queue order (130) is set earlier, when the graphics starts. The graphics' speed curve is not among these: it comes from the argument `tb-curve=2`.

## Graphics driver, environment

| Variable | Meaning |
|---|---|
| `NATIVE_METAL_DISABLE_DISK_CACHE=1` | compile every shader again. Always for tests |
| `NM_AIR_STRETCHES=0` | used by `tests/power/live.sh` and `freeze.sh` |
| `NATIVE_METAL_RAY_TRACING=1` / `=0` | ray tracing on / off for this one program, whatever the user's list says. Any other value counts as 0. Not set: the list decides |
| `defaults` key `NativeMetalRayTracingApps`, global domain (no variable) | the user's list of apps with ray tracing, bundle identifiers; changed with `raytracing on`, `off`, `list` (`apps/raytracing`). Read once, when the app makes its first Metal device |
| `NATIVE_METAL_RAY_HARDWARE=N` | in a program that has ray tracing, by the variable or the list, and only on an Adreno 750. Not set or `2`: boxes by the chip's ray instruction; `1`: triangles too; `0` or anything else: all in software. See [ray-hardware.md](ray-hardware.md) |
| `NATIVE_METAL_RAY_JOB_THREADS=N` | for tests: divides dispatches with rays into jobs of N threads, whatever they take. A large N can bring the long jobs back |
| `NATIVE_METAL_RAY_LOG=1`, `NATIVE_METAL_RAY_JOB_LOG=1` | for tests: prints how dispatches and render passes with rays were divided, and how long the parts took |
| `NM_V2_INLINE_WAITERS=0` | small jobs always go through the second thread, also when the program waits for each. To compare |
| `NM_V2_INLINE_COMMIT_MAX_OPS=N` | up to this many draws and dispatches (16) a job is handed over by the program's own thread in any case |
| `NATIVE_METAL_FORCE_SYSMEM=1` | for tests: render passes draw straight into memory, not in tiles |
| `NATIVE_METAL_INDIRECT_COMMANDS=0` | no indirect command buffers: none are created and the answers are no. Not set: on since `0083`. Up to `0a8d2877` the other way round, `=1` switched them on |
| `NATIVE_METAL_INDIRECT_DISPATCHES=0` | no dispatches in them; draws and patches stay (`0093`, `0095`) |
| `NATIVE_METAL_SLOTS_TRY=N` | for looking for faults in draws encoded by a shader: 1 flush and wait before every call, 2 a draw without instances before it, 4 visibility override, 8 a condition for every command when the range comes from a buffer, as before `0032` (32,768 commands at most) |
| `NATIVE_METAL_TESSELLATION=0` | no tessellation: patches are refused and `supportsTessellation` says no. Not set: on since `0083`, only on an Adreno 750 |
| `NATIVE_METAL_PER_SAMPLE=0` | fragment functions with `[[sample_id]]` and the like run once per pixel, and every sample gets the values of sample 0. Not set: once per sample since `0083`, at 2 or 4 times the cost |
| `NATIVE_METAL_MOBILE_TEXTURES=0` | no ETC2, EAC and ASTC textures (`0077`, `0096`) |
| `NATIVE_METAL_TILE_SHADING=1` | tile functions and image blocks of fragment functions (`0051`, `0054`). Not set: refused |
| `NATIVE_METAL_RASTER_ORDER=0`, `1` | 0: raster order groups run unordered, as before `0049`. 1: the driver also says yes to `rasterOrderGroupsSupported`. Not set: ordered, and the answer is no |
| `NATIVE_METAL_BINARY_ARCHIVES=1` | binary archives, which hold names only (`0060`) |
| `NATIVE_METAL_TIMESTAMPS=1` | the GPU's time in counter samples (`0061`) |
| `NATIVE_METAL_FUNCTION_TABLES=0` | visible function tables only with ray tracing, as before `0071` |
| `NATIVE_METAL_REPORT_HANGS=0`, `1` | 0: programs are not told of a hung job, as before `0084`. 1: the window server is told, too. Not set: all but the window server |
| `NM_AIR_LOADS_BEFORE_STORES=0` | to compare: loads may move behind later writes, as before `0075` |
| `NATIVE_METAL_WATCH=1`, `2` | for looking for faults: shaders leave out writes (2: also reads) below 4 GB, where nothing of ours lies, and name the function. It changes the shaders, so times with it mean nothing and a fault can hide |
| `NATIVE_METAL_WATCH=3` | for looking for faults: every pass and every dispatch is a job of its own, named, with what is bound to it (`0048`, `0092`). Slow. Before `0097` and `0100` it lost jobs by itself, when a picture had more than could be on their way (`InflightLimitExceeded`) |
| `NATIVE_METAL_BASES=1`, `2` | for looking for reads of address 0: 1 a table of border colours everywhere, 2 empty places filled (`0048`) |
| `NATIVE_METAL_WAIT_FOR_ROOM=0` | a job for which there is no room is an error and lost, as before `0097` and `0100` |
| `NATIVE_METAL_SMOOTH=N` | the window server's savings in another program, N as below without the 256. For tests |
| `NATIVE_METAL_PROFILE=1` | prints what took the time in jobs of 8 ms and more. When a job does not end, also a line for each of the last 64 that did (`0107`) |
| `NATIVE_METAL_ORDER=N` | for looking for faults: the first N lines of what the program hands over, in its order, with the buffers each step reads and writes: addresses and sizes, never contents (`0108`) |
| `NATIVE_METAL_RAY_NOTES=N` | for looking for faults: a line for every ray at N steps and each multiple, N a power of two (`0105`, `0108`) |
| `NATIVE_METAL_RAY_STEPS=N` | a ray ends after N steps, 16384 if not set (`0112`); 32768 is the limit of `0109`, 65536 that of before. Rays that are ended can have wrong answers |
| `NATIVE_METAL_RAY_FAR=0` | the order in the box tree as before `0106`, to compare |
| `NATIVE_METAL_DISABLE_CS_TPG_SPEC=1` | to compare: big buffers as before `0037` |
| `NATIVE_METAL_PULL_MODEL=1` | for tests: `supportsPullModelInterpolation` says yes. The functions `interpolate_at_*` work either way |

### The window server's savings

`notifyutil -s org.unixnu.tb321fu.smooth N -p org.unixnu.tb321fu.smooth`, on the tablet, at once and until the next start. Only the window server listens (`0098`). N is 0, as built, or 256 plus the sum of:

| Bit | Meaning |
|---|---|
| 1 | the first of a picture's two jobs is handed over by a second thread (`0099`). After a job the kernel refused, 10 s of the old way |
| 2 | that thread plans without the device's lock (`0101`); needs 1 |
| 4 | the compositor does not wait for the handlers of a job that is with the kernel (`0099`). Off as built |
| 8 | measure; read with `notifyutil -g org.unixnu.tb321fu.smooth.0`, `.1` and so on (`0098`, `0101`, `0104`, `0110`, `0111`; the last is `.113`). What each one counts stands in `Smooth.inc` |
| 16 | tables are cleared only where they were written (`0102`) |
| 32 | the kernel is asked for a program's memory on another thread (`0110`). Off as built: no gain in 8 pairs |
| 64 | the second job is prepared while the first is on its way (`0111`); needs 1. Off as built: no gain in 8 pairs, and the compositor took 0.50 ms longer |

As built 1, 2 and 16 are on (`0103`). `256` switches everything off, `275` is the same as built.
