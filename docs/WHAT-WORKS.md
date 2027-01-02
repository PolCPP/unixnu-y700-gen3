# What works on this tablet, and how

**2027-01-02, diagnostic update.** A [separate BOE .184 test](boe184-sleep-observations.md) recorded watchdog progress while the login window was stalled. `lab/sleep-summary.py --require-wifi-up` checks the last station heartbeat before launchd begins shutdown for full wakes on a known network.

Lenovo Legion Tab Y700 Gen 3 (TB321FU, "kirby"), 12 GB / 256 GB, stock Android 15 (ZUI 17.0.12.136), boot loader
unlocked, slot a. macOS 27.3 (26C5035r). State of 2027-01-02. "Works" means tried on the tablet, not only built.

All of it is in one version, the code in this repository, tried from memory on 2027-01-02. Image `a09f7479`, kernel `023e525833021b22`, installed 2027-01-02, 12:34. Many of the numbers were measured with earlier images, started from memory: [llm/state.md](llm/state.md#versions) says which.

**New in this image** (`ufs/0009` corrected, graphics patches `0113` and `0114`, a new wait in `ufs/0008`, USB 3 repairs):

- **Programs keep working after a USB drive was plugged in.** Until now macOS took its own system disks for removable ones, and after the first USB drive some programs could no longer read the system's files until the next restart. Photo Booth closed itself, for example. Our own mistake, in every version since 2026-12-28. See [Faults found on the way](#faults-found-on-the-way-useful-for-other-ports).
- **Reading from the storage one piece after the other takes a third to half of the time.** See [SPEED](SPEED.md#waiting-for-the-storage).
- **Two graphics repairs by [ainexur68](https://github.com/ainexur68)**: shader libraries load from an address without `file://`, and often used ones are no longer thrown out of a full cache.

**New in the image before, `6b009182`** (graphics patches `0097` to `0112`, kernel patch `adreno740/0004`, display patch `gopframebuffer/0010`):

- **No graphics job is lost any more when too many are on their way.** The driver now waits for room, as on a Mac. Before, such a job was thrown away, and its program got an error and wrong results. See [Repaired in this version](#repaired-in-this-version).
- **The memory of ended programs is given back.** In every version since at least 2026-12-30 the graphics buffers of each ended program that used Metal stayed in memory, until macOS closed programs. See [below](#memory-that-ended-programs-left-behind).
- **Scrolling misses fewer pictures:** with one window behind the Finder 1.4 % of the refreshes in place of 5.2 %, with four 5.3 % in place of 22.6 %. See [Speed at rest and in games](#speed-at-rest-and-in-games).
- **The fallback to 60 pictures a second comes later:** only when more than half of the last 90 moving pictures came unevenly, not 35 in 100.
- **[Quicker calls between the cores](#calls-between-the-cores) are on** once their plugin for Tablet Controls is installed.
- **Ray tracing:** quicker when one thing lies very far away from all others (`0106`), and a single ray ends earlier (`0109`, `0112`), so that a picture with very many things at one place stays away from the graphics' time limit: no hang in 24 runs, before 2 in 17. The price: more of the rays through such a pile can be wrong. See [Ray tracing](#ray-tracing).
- **Touch keyboard: no key stays down by itself any more** when the keyboard is hidden, or the tablet locked, under a finger. Tested on a Mac and, lying down, on the tablet.

The graphics tests ran again with image `73d9c76e` (patches up to `0103`) on 2027-01-01, with the same results as before. The one before it, `b1792d56`, was installed on 2027-01-01, 04:11.

**This image and `b1792d56` have the seven kernel ABI patches of pull request 7, included in the kernel patch series here:** [llm/state.md](llm/state.md#versions).

**New in `b1792d56`** (graphics patches `0048` to `0096`, and work on power, Bluetooth and USB). Its graphics tests ran on 2027-01-01, first with `c93daeb0`, which had the patches up to `0094`, then most of them again with `b1792d56` and no switch set by hand: the same results.

- **On by default now:** tessellation, fragment functions that run once per sample, draws, patches and dispatches encoded by the GPU, ETC2, EAC and ASTC textures, and pixels drawn in order (raster order groups). Before, the first three needed a switch each, and the last two were missing.
- **New, behind a switch:** tile shading and the image blocks of fragment functions, binary archives, timestamps of the GPU.
- **Old faults of the graphics driver repaired,** most of them in every version before: see [Repaired in this version](#repaired-in-this-version).
- **A program is told when its graphics job hung** and was thrown away. Before, its results were just missing.
- **Bluetooth answers 1 to 4 ms after a deep sleep,** in place of 13 to 20 s.
- **The charge limit is watched while the tablet sleeps.**
- **USB hubs, keyboards and mice:** one real hub tried on 2027-01-01, on the installed version: the receiver of a wireless keyboard with a touchpad, a stick, a 1 TB drive and a card reader were all there 4 s after the port had turned. Typing and pointing work, and the drives ejected cleanly. With this hub USB 3 speed only with its plug one way round; a stick straight in the tablet does both ways (see the table).
- **Tablet Controls** draws the system's Liquid Glass with nothing painted over it.

Before that, `0a8d2877` (installed 2026-12-31, evening), brought tessellation and functions once per sample (then off), compute functions with more than 128 MB in 1.2 ms in place of 204, pointers kept in variables, an empty graphics job in 117 us in place of 175, and [calls between the cores](#calls-between-the-cores), then on trial. `b8ed9ad1` (15:34 the same day) brought `bfloat`, barycentric coordinates, draw commands encoded by the GPU (then off), more ways to use a structure in ray tracing shaders, and fewer needless wake-ups in the storage driver. `45840513` (13:11) brought sleep and wake with a magnet, the clock at 24 MHz, and ray tracing for apps you choose. Tablet Controls and the touch keyboard are apps beside it. What was tried of each stands in its row or section.

**Finished graphics jobs were reported as failed** (error -10) in all versions with `patches/nativemetal/0009` up to `45840513`, whenever a program began to wait before the job was done: many of 180 jobs in our test, 0 with `0027`. Our own fault.

**Faults of earlier versions, cured since** (the first: long test passed on 2026-12-31 with image `9f34a365`: 99 minutes, and it answered every time)**:** in all of them up to `ee9c4e47` macOS's power service stops answering some time after the start, mostly within 30 to 90 minutes, and stays so: the battery display stands still. A restart helps until the next time; see [below](#faults-found-on-the-way-useful-for-other-ports). Those from 2026-12-28 up to `505c2367` can keep one processor core busy for up to an hour when somebody nearby uses AirDrop, which costs battery and makes the tablet warm. From the first version with deep sleep (2026-12-28) up to `31ccadb7`, the graphics read large areas of memory 14 to 25 % slower after a deep sleep, until the next start (measured with `9c4ca88a`; the older ones have the same code). Up to `33434709` a graphics job of more than about 1 to 1.5 s freezes the desktop until a restart. Up to `9ecf03b7` the next deep sleep after the camera was used freezes the tablet: restart those first.

| Part | State | Where |
|---|---|---|
| Desktop, 8 cores, 11.1 GB of the 12 GB memory | works, Finder about 17 s after the kernel starts | `patches/xnu-12377`, `board.toml` |
| Graphics (Metal) | works, up to 903 MHz with the shared cache on; Geekbench 7's own checks passed at 834 MHz. See "The GPU stopped the whole tablet" below. A job of more than about 1 to 1.5 s is thrown away and the graphics start again: 6 of 6, back in 5 to 6 ms. Until then the picture stands still. The program is told (2027-01-01): 3 of 3 such jobs ended with the error macOS has for it, "Caused GPU Timeout Error", and about 2,300 to 2,400 jobs of a second program beside each were right. A program that waits for each small job gets its result 17 to 20 % sooner than with `505c2367` (1000 dispatches in a job, idle tablet; under load only 1 to 3 %) | `patches/nativemetal`, `patches/adreno740/0003`, `patches/unixnu/mesa-upper-bound.patch`, `package/gpu` |
| Graphics slower at rest, full speed in Game Mode | **the first works in our tests and is on since 2026-12-31 05:17. The second was never tried with a real game.** When nothing has happened for a quarter of a second the graphics go down from 903 to 500 MHz, and a finger or a job brings them back to the top at once. That saves about 0.22 W of 4.9 W with the desktop lit and idle (2026-12-31, the battery at rest, two pairs: 0.19 and 0.25 W). See "Speed at rest and in games" below | `package/gpu/GpuCurve.h`, `package/power/Tb321fuClocks.cpp`, `patches/xnu-12377/tb321fu-game-mode.patch` |
| Ray tracing | **experimental, off until you choose an app** with `raytracing on NAME`; only there `supportsRaytracing` says yes. Compute functions use the chip's own ray instruction, everything else is software. In compute, vertex and fragment functions: triangles, boxes, curves, instances up to 32 levels deep, motion, intersection functions. 271,295 rays compared with an M3, 0 wrong (without curves); curves have their own test. The first real app, GravityMark, runs with it, but very slowly, and with the older, longer limit for a ray the graphics hung in some runs in its first picture. See "Ray tracing" below | `patches/nativemetal/0009` to `0011`, `0015` to `0017`, `0019` to `0024`, `0078` to `0080`, `tests/gpu/ray` |
| 3D | six SceneKit scenes look like a Mac's (41 to 47 dB), 100 to 690 pictures a second at 1280x800; WebGL 2 and WebGPU in Brave work | `tests/3d` |
| Photos | shows pictures large, and its editor works: a test picture with 8 colours came out exact, 8 of 8 (2026-12-30). Photos asks for 10-bit "XR" pictures, which this driver cannot store; it gets ordinary 8-bit ones instead, so there is no extended brightness or colour range. By ainexur68, with two changes of ours | `patches/nativemetal/0018` |
| OpenCL | works; no `printf`, async copies or image format queries | `patches/nativemetal/0007` |
| Display | 120 Hz, straight from the compositor's buffers; turning, brightness. A window dragged by a script: 0 to 3 late pictures of 119, since the compositor stays on the fastest core (37 to 98 before). Scrolling misses 1 to 4 % of the refreshes, and 5 to 8 % with more windows behind each other, see "Speed at rest and in games" below. Sizes other than 1280x800 start fine, their speed was not measured | `patches/ufs/0006`, `patches/gopframebuffer`, `package/power` |
| Touch | several fingers; tap, scroll, drag, pinch; places right at 0, 90 and 270 degrees | `package/input` |
| Automatic turning | works, from the motion sensor; the tile Rotation in Tablet Controls locks it, or without that app an icon of Turn Screen (`defaults write local.turnscreen MenuBar -bool true`). The button for Control Center is built but **macOS does not start it**, see [llm/state.md](llm/state.md). The login screen turns too. Lying flat it comes up in the position of the last session (seen once); turning it by hand before the login was not tried | `package/audio/Tb321fuSensors.cpp`, `apps/turn-screen`, `apps/login-turn` |
| Wi-Fi | works, 93 to 150 Mbit/s measured; very slow while Finder's AirDrop window is open; after an AirDrop 1.7 to 2.2 MB/s at first and 3.9 to 4.9 MB/s 20 s later. Looks for a nearer access point when the link gets bad; not yet checked on purpose by walking around. After a crash of the Wi-Fi chip it comes back by itself: 6 of 6 crashes made on purpose, with Wi-Fi switched off 0, 0.3, 1, 3, 8 and 20 s later, within 40 s, the time switched off included. Its thread rests again when nothing is to do, see "One core was busy for nothing" below | `drivers/Ath12kWifi`, `package/wifi` |
| AirDrop | works in both directions with a Mac nearby; all times from 2026-12-30, files of 10 MB, from "Accept" until the file was there. **To the tablet:** set the tablet to "Everyone". 10 of 10 (image `93fe496f`), then 9 of 9 sends (image `2bdd77e3`; in a tenth round the test script could not press the Mac's button, so nothing was sent) in 0.5 to 11.7 s. The tablet was found in 1 to 5 s, the question came after 0.5 to 1.4 s, and the home Wi-Fi lost none of 200 pings in these ten rounds. A last check (image `11ea9ef5`): 2 of 2, found after 2 s, there after 1.2 and 1.7 s. Once in an earlier six sends the Mac did not find the tablet, see [llm/state.md](llm/state.md#open-problems-by-use). A question nobody answers is given up by the Mac after about 45 s. **To a Mac:** a MacBook's **lid must be open** (its AirDrop window need not be), and the two must have been connected once with the code the Mac shows. 5 of 5 (image `6bdd7953`): the question on the Mac after 0.4 to 0.6 s, the file there after 0.9 to 1.8 s, also when the window had been open for 30 s. With `11ea9ef5` the question came after 0.7 and 0.8 s; one file was there after 1.1 s with the right checksum, the other was not accepted because the test script missed the button. Checksums were compared with the image before (`0771f520`, also 5 of 5) and were right. macOS chooses the way by itself, sometimes the home Wi-Fi. With the lid closed the Mac still shows up on the tablet, but the question comes much too late or not at all. **After a deep sleep** of 300 s with the cable in, the Mac found the tablet in 3 s and the question came 0.3 s after the press. After a night with 28 short sleeps (cable in) two files of 10 MB arrived in 1.1 and 1.7 s. Not tried: an iPhone, a second tablet, the battery cost of the connections an idle Mac keeps open (about 5 small frames a second). `awdl=0` switches it off | `package/wifi/WifiAwdl.cpp`, `package/wifi/WifiAwdlCore.h`, `drivers/Ath12kWifi/src/nw_awdl_bridge.c`, `nw_awdl_proto.c` |
| Touch keyboard | works, typed into Terminal; its size follows the screen; needs the Accessibility permission again after each new build. Split in two halves, the keys, the bar's buttons and the line under it stay inside their half, and touches between the halves go to what is behind. Checked off the screen in 1,081,004 comparisons: 4,107 faults before, 0 after with the usual settings. On the tablet, lying down (2026-12-31): no line between the halves, no key over the edge, the gap belongs to the window behind, three keys typed into System Settings. Split and upright is not checked on the tablet. **Repaired 2027-01-01:** a window that is hidden under a finger is never told that the finger was lifted, so Delete could go on by itself, and Shift or Command stayed down for the whole system. Now everything held is let go when the keyboard hides or shows, another program comes to the front, or the tablet locks or sleeps, and half a second after the screen itself reports no finger. 44 cases on a Mac: 38 wrong before, 0 after. On the tablet, lying down, with simulated touches (2027-01-01): space bar, Shift and Delete each held while another program came to the front; afterwards the letters were back and typed, in small letters, and Delete had stopped; a finger resting on the space bar still moves the cursor. Lock and sleep under a finger were not tried there | `apps/touch-keyboard` |
| Bluetooth | works, keyboard paired. **After a deep sleep** the chip answers at once: after 1 to 4 ms in the 14 sleeps looked at, 5 of 5 in the series made for it. Before, macOS waited 10 s for it, gave up and started it again, 13 to 20 s in all. Typing on a connected keyboard right after a deep sleep was not tried by hand. | `package/bluetooth`, `Tb321fuBtRest.h` there |
| Speakers | work, held 18 dB below full (`audio-cap=18`) | `package/audio`, `hal` |
| Video decoder | H.264, HEVC, VP9, AV1 for QuickTime Player and Brave: 4K at 60 and jumps keep the full rate. Safari not tried. Needs the tablet's own firmware file, not included | `package/video`, `tests/video` |
| Brightness | the slider reaches the highest LED current the maker's driver uses; by eye that is around 500 nits, not measured. With automatic brightness on, macOS keeps the top third back in dim rooms; at 45 °C the driver returns to the normal maximum. The slider is brighter in the middle: half way gives the light that three quarters gave before | `package/power/Tb321fuBacklight*` |
| Automatic brightness | macOS's own, True Tone too, fed from the light sensor | `package/input`, `package/audio/Tb321fuSensors.cpp` |
| Storage | several reads and writes at once: reading 3169 MB/s, 94000 random 4 KB reads/s, writing 1930 to 1990 MB/s (2026-12-26). 32 threads at once with their own blocks written and read back: 0 wrong, 0 failed, also after a deep sleep (2026-12-31, `tests/crowd.c`). Reads of 16 to 256 KB one after the other take a third to half of the time they took before (2027-01-02, installed since `a09f7479`), see [SPEED](SPEED.md#waiting-for-the-storage). | `patches/ufs/0008`, `patches/ramblock/0004`, `docs/SPEED.md` |
| Closing the cover | **works with a magnet** (2026-12-31), tried by hand several times, also with a deep sleep of 98 s: it sleeps when the magnet comes near and wakes when it goes. **A real cover was not tried.** Off until `kern.tb321fu_cover=3` or the tile Cover in Tablet Controls. Either pole works. After 10 sleeps in a minute it pauses for 20 s, so that a loose magnet cannot keep it going up and down. See "The cover" below | `package/power/Tb321fuCover.cpp`, `Tb321fuCoverLogic.h` |
| The clock at 24 MHz | **works in our short tests; on in the installed image, in a build of your own only with `CLOCK=1`**, the start argument `tb-clock=1` (2026-12-31). It makes Swift's timers punctual. See "The clock" below | `patches/xnu-12377/tb321fu-timebase-*` |
| Quicker calls between the cores | **on by default since 2027-01-01,** by the plugin [Quicker core calls](../apps/tablet-controls/addons/core-calls/README.md) of Tablet Controls, which sets `kern.tb321fu_ipi_auto=1` at login. Without the plugin they are off. Two threads that answer each other 28.7 -> 17.6 us, the wait for an empty graphics job 214 -> 154 us. See "Calls between the cores" below | `package/power/Tb321fuIpiAuto.*`, `patches/submodules/ArmCpu.patch` |
| Tablet Controls | one icon in the menu bar and one panel for turning, touch keyboard, charging, full speed, PIN lock, cover and ray tracing, and a page for plugins. Held upright macOS may hide the icon behind its "«"; tap that first. Seen on the tablet, 2027-01-02. New: the glass is the system's own without a veil, what is on has a coloured round symbol, and the panel takes the focus while it is open, because macOS draws the whole glass only there. It runs on the tablet and was seen there, in screenshots beside the system's own glass | `apps/tablet-controls` |
| USB accessories | a USB 3 stick works at 5 Gbit/s just by plugging it in (107 MB/s read, 33 MB/s written); tried in one socket, the plug both ways round. **Hubs:** one tried, in the first socket, after a start from the storage and a sleep: keyboard, touchpad, two drives and a card reader are recognised. Pull the hub out, plug the computer's cable in, and the console is back by itself. **The plug's side matters:** one way round the hub runs at USB 2 speed, because its USB 3 half tries to connect again and again and fails; turned over it runs at 5 Gbit/s. The same 499 MB file on a stick in the hub: 15 MB/s written and 20 MB/s read at USB 2, 32 and 93 MB/s at USB 3, the same checksum every time. A stick straight in the same socket runs at 5 Gbit/s both ways round, so the hub or its cable is the likely cause, or too weak a signal through both together. If a hub is slow, turn its plug over. Not tried: a wired mouse, sleep with it plugged in. The second socket needs `kern.tb321fu_usb_auto=2` and has USB 2 only; not tried either. Three faults in the start and stop of USB 3 when a clock does not answer were found by review on 2027-01-02 and repaired; tested on a computer (`tests/usb3`) and with a stick on the tablet: 5 Gbit/s with the plug either way round, 300 MB written and read back without an error. The faults themselves were not provoked there (2027-01-02, installed since `a09f7479`) | `package/usb` |
| External screen over USB-C | **no picture yet.** A USB-C to HDMI adapter with a 4K TV, which works on a Mac, stays dark. A test version, started from memory on 2027-01-01, notices the adapter and the TV (four lanes), but sends no picture; it is not in this repository yet. [What is known](llm/state.md#an-external-screen-over-usb-c) | none |
| Microphones | both work, 48 kHz stereo; they run only while a program records | `hal`, `package/audio/Tb710fuMicHw.c` |
| Front camera | works in Photo Booth, 29.2 to 29.7 pictures a second, none late; FaceTime not tried. Needs the sensor's settings from your own tablet, not included | `apps/webcam`, `package/camera` |
| Rear camera | a second USB webcam, "Rear Camera": 29.2 to 29.7 pictures a second, none late, and switching between the two works both ways (2026-12-29). A second process of the same program (`--rear`) runs it, plugged in 3 s after macOS has opened the front one, or after 60 s. Only one camera runs at a time; a lock file sees to that. One picture was judged by eye on 2026-12-30, in weak light and in the usual landscape position: upright, not mirrored, natural colours, grain from the weak light. The focus motor is driven: the lens moves and an automatic focus is on. The focus works, judged by eye in Photo Booth on 2026-12-31. Photo Booth can use both cameras, one after the other (2026-12-31). **Not tried:** the other three positions, good light. Settings as for the front one, plus a part for the lens | `apps/webcam` |
| Macro camera | raw pictures only, for tests | `tests/camera` |
| Battery level, volume and power buttons | work. A press of the power button counts also while the tablet is falling asleep or half awake: the screen is asked for again until it is on. Two real presses after a deep sleep were right: one after 30.6 min (image `68bf4c5a`), and one after 23 min that was so short that the driver did not see the button down any more; the screen was on 222 ms later (`ee9c4e47`, 2026-12-30). The rest is checked on a computer, 33 scenes. **Not tried by hand:** a press together with Volume Down | `package/power`, `tests/wakepress` |
| Charge limit and passthrough (off by default) | work (2026-12-30). **Limit:** in System Settings > Battery with macOS's own slider (80 to 100 %), or 50 to 95 % in Tablet Controls (before: the plug icon in the menu bar) or `kern.tb321fu_charge_limit`; the lower one counts. At 80 % it paused at 81 % ("Charged to 80% Limit"); going back to 100 % asks as on a Mac. Charging starts again 5 % below the limit. **Passthrough** (`kern.tb321fu_charge_bypass`): the charger feeds the tablet and the battery rests: 0 mA while the port delivered 3.9 to 5.0 W. Off again, it charged after 20 to 40 s. 45 s asleep in a pause: nothing used, still paused. **Limits:** a weak port and a heavy load together still draw on the battery. Once, after a pause, the port gave only about 1.3 W for 3 minutes and the battery the rest; it did not come again. **Asleep** (new) the limit is watched too: the tablet wakes dark for a look, about 12 s, and rests the battery when the limit is near. With a limit of 91 % and 89 % in the battery it took one look after 61 s and stopped at 90.00 %. By calculation 5 or 6 looks while it fills, then one every 2 to 4 hours. Plugged in while it is already asleep, it still charges past the limit until it wakes, unless the level was within 4 % of it when it fell asleep. Only with a limit set; `kern.tb321fu_charge_watch=0` switches it off. Android, started while a pause was active in macOS (limit 75 at 87 %), charges again: 87 to 88 % within three minutes, the voltage rising (seen once). Not tried: taking the plug out and in during a pause | `package/power/Tb321fuChargeLimit.h`, `Tb321fuChargeWatch.h`, `Tb321fuBattery.cpp`, `Tb321fuSmc.cpp`, `apps/turn-screen/charge.swift` |
| Battery health | System Settings shows Maximum Capacity 97 % and "Normal", from the gauge's own figures | `package/power/Tb321fuBattery.cpp` |
| Sleep and wake | deep sleep: cores, memory, graphics, display, storage, sound and Wi-Fi rest. Asleep after about 7 s; the graphics are back in 6 ms, Bluetooth after 1 to 4 ms, Wi-Fi after 4 to 16 s, once 28. 15 of 15 sleeps were good, the longest 4 h 40 min, all with the cable in; then two more without it, about 30 min and 4 h. The memory rested 77 % of the time. **Battery: about 1.3 % an hour** (96 to 90 % in about 4.5 h without the cable, one measurement, read from the whole percents on the screen); an earlier step used 7.6 % an hour, the first version about 10 %. The chip's main supplies stay on. Also good with Photo Booth left open (two images): 45 s asleep, memory at rest 34.8 s of it, the picture back 283 ms after the wake. Versions up to `9ecf03b7` froze after camera use. How it works: [llm/sleep.md](llm/sleep.md) | `patches/xnu-12377/tb321fu-platform-sleep.patch`, `package/power`, `package/gpu/GpuRest.h` |
| PIN lock (optional) | a PIN instead of the password on the lock screen and after a start, from the OPPO Pad Mini project; also keeps two system programs from using a core each while nobody is logged in | `apps/pin-lock` |
| Password dialogs and lock screen | work | `package/KeyStore.cpp`, `patches/submodules/AppleKeyStoreState.patch` |
| Apps tried | Zed, VS Code, T3 Code, WordCraft, PhotoCraft, DBngin (Redis, PostgreSQL), Yerd, Vorssaint, Tinycast, TablePlus | |
| Start menu (macOS or Android) | written to `boot_a`; macOS starts without a computer, desktop after 65 s. Android chosen with the volume keys, recovery and the charging screen start through it too. The menu shows for 5 seconds at every start, then macOS goes on behind a logo with a bar; after going to Android and back with the volume buttons it shows its text instead. Menu, logo and bar are drawn across for a tablet held with the panel's top to the **left**, as macOS shows its picture. Our first turned version had the top to the right, so it stood upside down in the hand: check how your device is held before you turn anything. Now all three stand upright, judged by eye on the tablet (2026-12-30, image `2453a2e3`). Android starts through it at 97 and 98 % battery; at exactly 100 % Android hangs, Lenovo's own fault, see [TROUBLESHOOTING](TROUBLESHOOTING.md#android-hangs-with-a-full-battery) | `dualboot`, `scripts/pack-tb321fu-dualboot.py` |
| Restart and Shut Down from the menu | work: a restart is back on the desktop after 70 s; with a charger attached, shutting down ends in Android's charging screen | `package/power/Tb321fuButtons.cpp` |
| Bigger Data volume | works: 133 GB over two partitions | `patches/ramblock/0003`, `patches/ufs/0007` |

## Known faults

- **`pipe2` does not work in image `0a8d2877` and older ones:** a program that calls it gets 0 and 0 in place of two new descriptors, and the two stay open. `pipe` is right. Cured in `b1792d56` by the patches of pull request 7, together with `FD_CLOFORK` (a descriptor that a child does not inherit), which `fcntl` ignored. Two small differences to a Mac remain: [llm/patches.md](llm/patches.md#macos-runtime-abi-2027-01-01).
- A kernel built on Linux stopped at the start while copying a signed block descriptor. With the same patches it gets past this place (ainexur68, a 12/256 tablet); daily use of such a build is not verified. Kernels built with Xcode are not affected.
- Half precision numbers below 0.00006 count as zero, and 8-bit pictures are filtered with a little less precision than on Apple's
  GPUs: the Adreno 750 does both in hardware. Apple's Canny filter gives other edges in 2 % of the places.
- A kernel can keep at most 16 KB of its own arrays for each thread.
- Ray tracing is off for all apps but those you choose. The Adreno
  750 has hardware for it; it helps in compute functions, not yet in vertex and fragment functions, with motion or with curves.
- A graphics job cannot be interrupted: the picture stands still while a long one runs. After 1 to 1.5 s it is thrown away, and since `0084` the program gets an error. The window server is the exception: it is not told of a lost job of its own and goes on with the next picture (`0094`), because we do not know what it would do with such an error.
- **Missing in Metal:** mesh and object functions; the 10-bit "XR" formats 552 to 555, which the chip does not have (an app that asks for such a layer gets 8 bits, `0018`); the vertex format 55 (RGB9E5); a pass into several layers of a depth texture that also has smaller levels; Metal 4. Each is refused with an error or a clear "no". `tests/gpu/translator/sweep.py` lists from about 930 small shaders what the translator refuses.
- **Mesh shaders are not offered.** Asking for such a pipeline gives an error; before `0064` it ended the program. Lenovo's own Vulkan driver (Android 15, ZUI 17.0.12.136, Vulkan 1.3.128 for the Adreno 750, asked with `adb shell cmd gpu vkjson`
  on 2026-12-31) lists 145 extensions, ray queries among them, and no mesh shader extension. Newer Mesa (26.2-devel) names performance counters for mesh draws for this whole family of chips, but describes no packets or shader stage for them on this one. So whether the chip could do them is still not known. We looked at doing them in compute functions instead and left that out: three or four large patches for something no app here has asked for.
- **Tile shading** (functions for whole tiles, and the image blocks of fragment functions, `0051`, `0054`) is off unless a program is started with `NATIVE_METAL_TILE_SHADING=1`: 42 of 42 checks. Such a pass is drawn in parts, and its pictures are stored and loaded between them, so it is not the saving it is on Apple's chips. **Refused:** image blocks with several samples or layers, writing multisampled pictures from a tile function, more than 64 bytes a pixel, rays or visibility counting in the same pass. Image blocks in compute functions need no switch (`0050`): 42 of 42.
- **Commands encoded by the GPU** (indirect command buffers) are on since `0083` and `0095`: draws, patches and dispatches, encoded by the processor or by a shader. Before, draws needed a switch and the rest was refused. 2027-01-01: draws 90 of 91 checks (the one left asks whether they are off without the switch, which is no longer so), patches 63 of 63, dispatches 53 of 53, with rays 22 of 22. **Limit:** a range from a buffer works in up to 33,554,432 commands (tried up to 200,000). `NATIVE_METAL_INDIRECT_COMMANDS=0` switches them off for a program, `NATIVE_METAL_INDIRECT_DISPATCHES=0` only the dispatches.
- **Raster order groups** are kept since `0049`, 33 of 33 checks; before, a function that asked for them ran unordered. The driver still says no to `rasterOrderGroupsSupported`, unless a program is started with `NATIVE_METAL_RASTER_ORDER=1`. So an app that asks first does not use them.
- **Binary archives and GPU timestamps** are behind switches (`NATIVE_METAL_BINARY_ARCHIVES=1`, `NATIVE_METAL_TIMESTAMPS=1`). Such an archive only holds names, no finished shaders; the driver has its own shader cache.
- **Limits of the repairs:** when one buffer is bound under two numbers, a thread that exchanges two values between them can still read the new one (`0075`). A kernel's `read_write` texture inside an argument buffer is only read freshly after `fence()` if all textures of its kind there are `read_write` (`0072`). `texture.write` with a level in a vertex or fragment function writes to level 0.
- `bfloat`, barycentric coordinates, `interpolate_at_*` and `get_sample_position` work since `0026`: `bfloat` 55 of 55 checks, barycentric 36 of 36, places in a pixel 18 of 18.
- A fragment function that should run once for each sample (`[[sample_id]]`, `[[sample_perspective]]`) does so since `0083`: 28 of 28 checks. It costs 2 or 4 times the work of one run per pixel, as it must. With `0a8d2877` it needs `NATIVE_METAL_PER_SAMPLE=1`; up to `b8ed9ad1` there is no cure.
- `git` and the compilers need Apple's command line tools, which ask for a licence.
- Changing the account password was not tried since the key store works.
- One memory access takes 182 ns, 101 in Android, though the memory runs at its highest clock. Cause unknown.
- 180 degrees and an unplugged charger were not tried.
- After a USB stick was unplugged and the tablet had slept, the Mac no longer saw the USB console. Restarting the port with `kern.tb321fu_usb`
  (2, then 0) brought it back. `consoleCare()` in `package/usb/Tb321fuUsbWake.cpp` should do that by itself; it has not been needed yet, so it is untested.
- After Wi-Fi is switched off and on, the first join can take about 10 s.
- The port wakes by itself when a computer or charger is plugged in and rests again 5 s after the cable is out (2026-12-29): a computer saw the
  tablet after a start from the storage, about 2 s after the port was put to rest by hand (5 of 5), and after two unpluggings. Before, a computer
  saw nothing after a start from the storage. Not tried with it: a USB stick after such a start, and a deep sleep.
- Notices "App Background Activity" can come up after a start: two from the halves of Turn Screen, three or four with Tablet Controls, from its parts and `login-turn`. After a start without anything newly installed none came (2026-12-31 14:09), so they seem to follow a newly installed program. Only cosmetic.
- `audiomxd` and `configd` use a core each at the login window until somebody logs in: a fault of macOS, held back by the PIN lock's helper.

## Repaired in this version

Faults of our graphics driver in `0a8d2877`, most of them in every version before it. They were found with our own test programs; whether an app ever met one is not known. All but the last three rows were tried on the tablet on 2027-01-01 with image `c93daeb0`, 0 wrong. The faults in the last three rows are in `b1792d56`, too. The number is that of the patch in `patches/nativemetal`.

| Was wrong | Patch | Checks now |
|---|---|---|
| copying into a texture of the format RGB9E5 hung the graphics, every time. Drawing into it is refused now, as on a Mac | `0065` | 48 |
| a pass into several layers cleared and stored only the first | `0066`, `0085` | 21 |
| lines and wireframes were rectangles one pixel wide, and hit other pixels than on a Mac (with one sample) | `0067` | 15 |
| a clear value outside the range of a whole-number format | `0068` | 97 |
| mipmaps of 3D textures | `0069`, `0088` | 72 |
| fast loading of files (MTLIO) never finished | `0070` | 32 |
| visible function tables needed the switch for ray tracing | `0071` | 6 |
| a `read_write` texture read after `fence()` gave the old value; what a kernel wrote to a texture buffer was lost, and with lengths that are no multiple of 64 bytes again; a fragment function read the wrong pixels of a cube's faces | `0072` to `0074`, `0086` | 37 |
| exchanging two values of a buffer (`t = a[i]; a[i] = a[j]; a[j] = t`) could give one of them twice | `0075` | 13 |
| `pack` and `unpack` for sRGB colours counted them as linear; 12 other packed types were refused | `0053` | 34 |
| a sampler's `min_lod`, `max_lod` and bias in a shader were ignored | `0058` | 40 |
| copies of RGB10A2Uint came out 0 | `0087` | 48 |
| depth textures with levels, and resolving depth and stencil | `0056`, `0057` | 48 |
| asking for the size of a heap, or for a mesh pipeline, ended the program | `0055`, `0064` | |
| the program was not told of a job that hung | `0084`, kernel `adreno740/0003` | 3 of 3 |
| with too many jobs on their way the next one was thrown away: its command buffer ended with an error, and of one made of several jobs the rest never ran. The driver allowed 256; the kernel's ring, which all programs share, holds about 170 (calculated) | `0097`, `0100` | 8, also with two such programs at once and a third beside them (image `bb8d030e`, patches up to `0100`) |
| the graphics memory of ended programs stayed behind, see [below](#memory-that-ended-programs-left-behind). In `b1792d56`, too | kernel `adreno740/0004` | 0 blocks left, about 40 a start before |
| ray tracing: one thing very far away from all others made every ray slow, because the others all fell into a few cells of our box tree and were ordered by number there: 7,470 steps a ray on average in place of 530 (50,000 things, one 1,000 times further away). The answers were right | `0106` | 618 steps; 10 scenes of 1,024 rays with the same answers as Apple's driver. On a Mac; its speed on the tablet was not measured |

Most have a switch to go back, for comparing: [llm/switches.md](llm/switches.md#graphics-driver-environment).

### Memory that ended programs left behind

In every version since at least 2026-12-30, up to `b1792d56`, the kernel kept the graphics buffers of each program that used Metal after the program had ended, about 40 blocks at each start. Everyday use fills the memory slowly. After about 30 runs of a 3D program 73 GB of address space had gathered, compressed and swapped out; then macOS had no more room for compressed memory and closed programs.

The cause was ours: for each mapping it takes back the kernel gets a reference that it has to release, and our graphics driver did that for one kind of buffer only. With `patches/adreno740/0004` 0 blocks stay behind, however the program ends. **In older versions a restart gives the memory back.**

## Ray tracing

Experimental, and off by default. The Metal driver traces rays with our own box tree and our own walk through it. In compute functions the walk asks the ray tracing unit of the Adreno 750 which boxes a ray meets; motion, curves and rays from vertex and fragment functions are ordinary shader work.

- **Choose an app:** `raytracing on GravityMark` (a name, a place or a bundle identifier; the command is `apps/raytracing/raytracing`), then quit the app and open it again. `raytracing off ...`, `raytracing list`. No password, no restart of the tablet. Tablet Controls has a tile for the same list. For one program from Terminal: `NATIVE_METAL_RAY_TRACING=1 /Applications/Some.app/Contents/MacOS/Some`; `=0` keeps it off whatever the list says.
- **What macOS then answers in that app:** yes to `supportsRaytracing`, `supportsRaytracingFromRender` and `supportsPrimitiveMotionBlur`. No to `supportsFunctionPointers` and `supportsFunctionPointersFromRender` (functions cannot call themselves, and none can be added to a finished pipeline) and to every Apple GPU family. An app that only looks at the family goes on without ray tracing.
- **Never:** the system's own programs, WebKit's helpers, programs that are not inside an app.
- **A ray has an end:** after 16,384 steps through the boxes (`0112`; 65,536 up to `0108`, 32,768 with `0109`) it stops, and its answer can be wrong. Only rays through a pile of very many things at one place come near that: in 13 other scenes of ours the longest took 9,365. In a heap of 100,000 things that all overlap no ray was ended (the longest 14,053), in one of 200,000 it was 16 of 1,024, and 7 answers were wrong; with 32,768 steps none were. The driver says once in its log when it ended a ray.
- **Tried so far:** who is on the list and who is not, on a Mac with the driver's own function (54 questions, 0 wrong), and the command (26 checks, 0 wrong). Our test app on the tablet (`apps/raytracing/test`: answers, rays, Apple's Performance Shaders, long frames): 19 checks, 0 wrong.
- **The first real app** (GravityMark 1.89, 2026-12-31, 50,000 asteroids at 1200x700). We only ran it. It needs a place on the list above, and up to `0a8d2877` also `NATIVE_METAL_INDIRECT_COMMANDS=1`; since then it goes without. With `b1792d56` and no switch set it ran 60 s in normal mode and twice 100 s with ray tracing, until our time limit, without a hang. **Hangs in normal mode: none seen since the repair of our driver.** They came only with diagnosis messages on (`NATIVE_METAL_WATCH=3`, every pass and every dispatch a job of its own): with `b1792d56` in 2 of 8 runs of 45 to 60 s, from about 40 s on in every picture, 1 to 2.5 s each time. The driver recovered all 8 times. The cause was very probably in our driver: a picture is then about 256 jobs, more than could be on their way at once, and the job that was refused was thrown away. In both bad runs that hit the very picture in which the hangs began. `0097` and `0100` wait for room and hand the job over again. Since then, with the same messages on: 14 runs of 60 s in a row, the last three with the patches up to `0103`, 0 hangs, 0 refused jobs, 0 cut command buffers. At the old rate 14 good runs come by luck in about 2 of 100 cases, so this is "no hang seen since", not a proof. **Normal mode** runs and looks right, about 5 pictures a second. **Ray tracing mode runs, but is not good yet:** very slow, by the log of its ray jobs less than 1 picture a second. **In some runs the graphics hung once in this mode and recovered:** seven times in the kernel's log of 2027-01-01, with the patches up to `0103` and up to `0107`, in the first picture wherever the log tells which one it was. There all 50,000 things lie in one pile, a box only 17 units wide. A ray through it meets thousands of them, and single jobs took 926 to 952 ms; at 1 s the kernel takes a job for hung. Later pictures have no such rays. Whether the program makes the pile itself: by the order of its calls, as our driver notes them, it does: a compute step that stands at the start of pictures 2, 3 and 4 is missing in picture 1. Nothing of ours was found missing or out of order. That is concluded from the order of the calls; the data were not looked at. `0109` and `0112` end a ray sooner. Runs in this mode, 34 s each, the limits in turn. **16,384 steps: 0 of 24 runs hung,** the longest ray job usually 0.20 to 0.25 s, never above 0.47 s. 32,768 steps: 0 of 19, usually 0.41 to 0.49 s, but once 0.73 and twice 0.92 s, too near to the kernel's 1 s. 65,536 steps, in the same two series: 2 of 17, usually 0.80 to 1.02 s, the two that hung 1.38 and 1.49 s. All runs with the oldest limit, and about half of the others, also had `NATIVE_METAL_DISABLE_LRZ=1`. 0 of 24 beside 2 of 17 can be luck (about 1 in 6); what speaks for the cure is the length of the jobs. **Rays through such a pile are not exact,** neither before `0109` nor since. Two hangs of 2026-12-31 in the same mode looked different in the registers (the whole drawing pipeline busy, not one core); why was not found. Something also reads from address 0: a compute function over the whole screen, once in each picture, also in normal mode. That has nothing to do with the hangs, and its cause is open, too. With `b8ed9ad1` the picture was too bright and letters were missing; it has not been judged again since. No other app or game was tried.

  | Driver with patches up to | Wrong writes of ours | Longest ray job | Hangs |
  |---|---|---|---|
  | `0033` | not counted | not measured | 9 recoveries in 40 s |
  | `0040` | 16 | 859 ms | 2 |
  | `0047` | 0 | 25 ms | 1 |

- **Structures chosen in the shader** (`0031`, `0033`): a shader may choose between bound structures by a condition or in a loop, keep them in local arrays and structs, also beside buffers and textures, nest such choices, and do the same with tables of intersection functions. On the tablet 100 checks, 0 wrong (`tests/gpu/as.mm`). Before, such a shader was refused, or the search was left out without a word when it was compiled without optimisation. Our test app gave the same as before with `0031`: 18 checks, 0 wrong, and again with `0033`.
- **An app whose ray jobs are stopped three times** (each takes the screen for about a second) gets errors instead of rays until it is started again.
- **What works:** triangles, bounding boxes, instances, instances of instances (up to 32 levels), motion of primitives and instances, curves, intersection functions and their tables, intersectors and intersection queries, in compute, vertex and fragment functions; building, refitting (a rebuild), copying and compacting structures.
- **Curves** (since 2026-12-31): every basis Metal has, round and flat, with all kinds of ends. Only the point where a ray enters a curve counts, as on a Mac. **Limits:** at a sharp kink about 1 ray in 1000 misses the curve or takes the second place where it meets it. A bent flat curve is calculated exactly, while Apple cuts it into straight pieces, so the edges differ a little. An intersector that names curves neither in its tags nor in its types meets none. Control point numbers that do not fit the basis are refused.
- **New with `0078` to `0080`:** reading intersection results in place, intersection function buffers, and rays from indirect command buffers. 45 and 22 checks on the tablet, 0 wrong (2027-01-01).
- **What does not:** `get_instance_count`, `get_acceleration_structure` and `get_intersection_params` in a shader, functions that call themselves: the pipeline is not made, and the error names what is missing. Metal 4: nil. A structure or shader the driver cannot handle is meant to give an error, not a wrong picture. **When several command buffers are on their way, the error can land on a neighbour of the one that caused it.**
- **How it was checked:** our own test programs (`tests/gpu/ray`) on the tablet, against an exact calculation and results from an Apple M3. In the main test 271,295 rays were compared with 0 wrong; one more lay on an edge, where both answers are right, and at 41 the exact calculation agrees with the tablet and not with the Mac. The other programs: render stages 25 checks, objects and tables 77, nested instances 61, motion 74, all right (image `ee9c4e47`). With the ray instruction all of them were run again, three times each (boxes by the chip, boxes and triangles, all in software), and a new program that traces the same 1.1 million rays both ways found no ray different (image `cf60bb6a`, 2026-12-31). Curves: 71 checks on the tablet, all right (image `cc5cec3e`), 76 on the M3; a check passes when at most 1 ray in 200 differs, and at most 1 in 2000 of all. **After that the shaders were made shorter again (`0020`); that version, with a longer test of 82 checks: all right (image `31ccadb7`, 2026-12-31: `curves` 82 of 82 checks right, short and full (41 and 74 s); `sem` 271,295 rays, 0 wrong (51 s), and as many again with the geometry types known only at run time, 0 wrong (58 s)).** No real app or game with ray tracing has been tested.
- **Speed,** measured on the tablet in our small test scenes, in compute functions: about 14 million rays per second in a single structure, 7 million with instances, 2 million with intersection functions (**in software, with a version of 2026-12-30; not measured again** since the walk became faster). Fragment functions can take several times as long. Building a structure of a million triangles took 0.14 s. That is enough for still pictures and simple effects, not for ray traced games. **Scenes nested several levels deep and scenes in motion are right, but their speed has not been measured.**
- Long dispatches and render passes with rays are divided into short jobs, so that the picture goes on.
- **Repaired with `0025`:** a structure or function table that a shader chooses between one and none was always taken. Shaders that do that drew wrong pictures in all versions before.
- **The chip's own ray instruction** (`patches/nativemetal/0021` to `0024`): all scenes of our main test take the graphics 2.6 s in place of 5.5 s in software, one structure of 100,000 triangles 163 ms in place of 565 ms. Tiny scenes gain nothing, some take longer. `NATIVE_METAL_RAY_HARDWARE=0` switches it off. **Known limit of the software way:** with 3,000 long triangles that all reach across the scene and every hit counted, one piece of work takes 0.1 s, and the picture waits that long. By the instruction it is 0.04 s. A first experiment (`0019`) reached 10 to 15 times, with a program that knows opaque triangles only; ordinary programs do not get that. For people who want to use it elsewhere: [llm/ray-hardware.md](llm/ray-hardware.md).

## Tessellation

New with `0040`, on by default since `0083`. `NATIVE_METAL_TESSELLATION=0` switches it off for a program; such a pipeline is then refused with an error.

- **Works:** `[[patch]]` functions for triangles and quads, all four ways to draw patches, every partition mode, step and format, up to 64 divisions; since `0082` also in indirect command buffers, put there by the processor or by a shader. The driver says yes to `supportsTessellation`.
- **Checked on the tablet:** 48 of 48 checks right, with 16,384 patches in one draw, with 1 and 4 samples, and with ordinary draws before and after (2026-12-31 and 2027-01-01). In indirect command buffers 63 of 63 (2027-01-01).
- **Does not work, with an error:** `MTLBufferLayoutStrideDynamic`, any chip but the Adreno 750. The lists `vertexAttributes` and `stageInputAttributes` of a function stay empty.
- **Speed:** 4,096 patches drawn four times at 1200x800, the best of five, against the same triangles as a ready mesh:

  | Divisions | One sample: patches | ready mesh | Four samples: patches | ready mesh |
  |---|---|---|---|---|
  | 1 | 0.46 ms | 0.27 ms | 4.04 ms | 0.40 ms |
  | 4 | 1.04 ms | 1.42 ms | 4.27 ms | 1.63 ms |
  | 16 | 8.40 ms | 29.24 ms | 16.54 ms | 19.93 ms |

  A pass with patches is drawn straight into memory, not in tiles. With four samples that costs about 3.7 ms for each pass of this size, whatever is drawn.
- No real app was tried.
- Programs without patches get the same packets as before, word for word (compared on a Mac).

## Speed at rest and in games

New since 2026-12-31 05:17. Everything here has a switch ([llm/switches.md](llm/switches.md)). **The slower graphics at rest are on after a start** (argument `tb-curve=2`); back with `scripts/tb321fu-remote.py set curve 0`, for good with `tb-curve=0`. `beat` and `warm` below are off.

- **Slower at rest.** Until now the graphics ran at 903 MHz all the time, also when nothing moved. With the curve (`curve 2`) they step down to 500 MHz after 250 ms without work, 700 ms after the last touch, and only while nothing runs. They are woken by the finger or the job itself, not by a look every so often, and go straight to the top. If the rest was too short, the next wait is twice as long, up to 4 s.
- **What it saves:** about 0.22 W with a lit, idle desktop (4.87 against 4.65 W). The graphics as a whole take about 0.49 W there, so more than that cannot be saved in them.
- **The screen's light costs far more:** full in place of half brightness is 1.6 W. The whole tablet takes 4.8 to 4.9 W with an idle desktop at 59 % brightness.
- **What it costs:** in our speed test the middle of three runs lay within 1.4 % for all 24 figures, with and without it. Small single jobs: no difference that can be told from chance. A change of speed is answered after about 0.1 ms, 0.16 ms at most. The first job after 20 to 1,500 ms of rest: no difference seen, about 0.5 ms for a small and 0.8 ms for a large one either way (two rounds each; by calculation it could be up to 0.1 ms, which such a test does not show).
- **Smoothness: no difference seen.** Scrolling with a finger that the kernel moves 120 times a second, each time after 4 s of rest, 20 pairs in random order: 3.7 % of the refreshes missed at full speed, 4.7 % with the curve (p 0.81). The system itself was the cause for 30 of 4,540 pictures against 32 of 4,419. From the finger to the first picture 60.6 against 60.0 ms. A true difference of up to about 5 points could still hide in that. A window dragged by a script: 0.7 and 0.8 % late with it, 1.0 and 0.9 % without. (An older test after 30 s of rest, with a finger of only 60 places a second, had looked worse with the curve; it was not repeated.)
- **By hand,** 2026-12-31, with the curve on: scrolling and dragging were smooth.
- **No freeze** in 45 s of random changes of speed under the load that used to stop the whole tablet (2,277 changes).
- **It does not know every sign of life:** the driver hears the touch screen, not a Bluetooth keyboard or touchpad. There the first picture is the first sign. A blinking cursor keeps the graphics at full speed: smooth, but nothing is saved.
- **Game Mode.** macOS marks a game's process when it switches its Game Mode on. The kernel now counts such processes, and while there is one the graphics stay at 903 MHz. **No real game was ever started to try this**, and we do not know whether macOS switches Game Mode on by itself on this tablet. With the curve off it changes nothing, because the graphics are at the top anyway.
- **Full speed by hand:** `sysctl kern.tb321fu_full=60` holds it for so many seconds, 120 at most. Whoever is logged in may set it. The heat protection stays in force in every case. Tried on the tablet: from 500 to 903 MHz at once, for the time asked, then back.
- **Windows behind each other cost pictures, fewer since `0103`.** 2027-01-01, 120 Hz, a list in the Finder scrolled for 12 s at a time by a finger that the kernel moves, both ways in turn in one session, with the fallback to 60 switched off. Better in every pair:

  | Windows behind | Compared | Pairs | Refreshes missed | Compositor, for a picture |
  |---|---|---|---|---|
  | four | all savings against none | 5 | 22.6 -> 5.3 % | 7.9 -> 4.9 ms |
  | four | all savings against the early first job alone | 8 | 12.6 -> 4.6 % | 6.7 -> 4.9 ms |
  | one | all savings against none | 8 | 5.2 -> 1.4 % | 6.5 -> 5.2 ms |
  | one | the early first job alone against none | 8 | 5.1 -> 3.5 % | 6.5 -> 5.6 ms |

  The first row with one window was measured with the patches up to `0107`, the others with those up to `0103` or `0100`. **How much is missed without the savings depends on how the windows lie:** in an earlier session, with the windows partly stacked, it was 8.9 %, not 22.6 %. So compare only within a row, and versions only with the same windows open. (With `b1792d56` and one Terminal window behind, 9 of 10 runs missed 1.1 to 3.8 %.)
- **What saves the time:** a second thread hands the first of a picture's two jobs to the kernel while the compositor goes on drawing (`0099`); it plans that job without holding the lock the compositor needs (`0101`); and of the tables for textures only the places that were written are cleared (`0102`). Only the window server does this. To compare, on the tablet: `notifyutil -s org.unixnu.tb321fu.smooth 256 -p org.unixnu.tb321fu.smooth` switches all of it off, `0` in place of `256` on again. **Open:** some pictures still take over 15 % longer than usual, and after those a refresh is missed; cause unknown.
- **Two more savings did not help and are off.** One window behind, 8 pairs each. The compositor prepares the picture's second job while the first is on its way (`0111`): 2.82 % of the refreshes missed without, 2.70 % with it (difference -0.12 points, -2.01 to +1.82, p 0.90), and the compositor took 0.50 ms longer for each picture (3.81 -> 4.31 ms, p 0.008). On top of that, the kernel is asked for a program's memory on another thread (`0110`): 2.33 and 2.01 % (-0.32, -1.36 to +0.72, p 0.53), the compositor the same. Both worked without a fault: no memory refused, no early job failed. They need not be tried again for this.
- **The fallback to 60 pictures a second.** When pictures come unevenly, our display driver holds every picture for two refreshes for a while, 5 s at first. Up to `b1792d56` it did so when more than 35 in 100 of the last 90 moving pictures were uneven. One late picture counts twice, so every sixth one late was enough, and one bad moment at the start of a drag held 60 for 5 s: once 26.5 % of the refreshes were missed that way, and in several recordings of the night before it lasted for whole runs of 12 s. Now the limit is 50 in 100, one picture in four late (`gopframebuffer/0010`). `remote.py set steady 3` is the old limit. How often it still happens in everyday use was not counted.
- **Late pictures, tools and two more switches.** The kernel can note the moments between two pictures, and a script names a cause for every refresh that got no new picture: the finger, the app, the compositor or the graphics (`tests/display/late.c`, `late.py`). In our two longest scrolling tests 3 to 6 % of the refreshes were missed, mostly because the app had nothing new to draw; the system was the cause in 0.7 to 1 %. In shorter tests that share was 0.6 to 5 %, and we do not know why it varies so much. `beat 1` spreads the finger's places evenly over the pictures, as Android does: in our test the first picture came 3.7 ms later and more refreshes were missed (8 points, p 0.021, one series). `warm 5` wakes the compositor's core just before each picture: no difference seen in 12 pairs. Both stay off.

## The cover

A Hall sensor sees the magnet; its line is low while one is near. Three things kept sleep by magnet from working, and are cured:

- **The magnet, or a hand, on the glass counts as a finger,** and macOS stays awake for a finger. From the moment the cover asks for sleep, touch does not count until the cover opens, or until the screen has been on for 15 s with the cover closed.
- **The sensor hub changed the interrupt's settings** behind the driver. They are looked at and put back, and the hub is no longer asked for the Hall sensor while the interrupt is on.
- **The brake against a loose magnet** stopped after 4 sleeps in a minute, for five minutes. Now: 10 sleeps in a minute, then a pause of 20 s.

`kern.tb321fu_cover`: 0 off, 3 sleep and wake; whoever is logged in may switch between these two. The kernel forgets it at a restart; Tablet Controls sets it again at login. The rules are tested on a Mac (`tests/extras/cover-test.cpp`).

## The clock

The chip's counter runs at 19.2 MHz. Many of Apple's libraries take 24 MHz for granted, as on every Mac. So each Swift `Task.sleep` came late by a quarter of the time since the start: after an hour of uptime by 15 minutes. CoreAudio reckons with 24 MHz, too.

With the start argument `tb-clock=1` the kernel shows all programs a clock of 24 MHz (the counter times 5/4). Back: leave the argument out.

| Tried on the tablet, 2026-12-31 | Result |
|---|---|
| speed of the clock, `tests/clock/clockcheck` | 24.0 MHz, no drift in 60 s; 0 of 200,000 readings outside |
| reads that need the kernel's help | 0 in ten million |
| new programs | 300 of 300 start |
| Swift's timers | punctual |
| pictures at 120 Hz | 0 late of 350 |
| speed of the graphics | within 2 % |
| after a deep sleep of 98 s | right |
| sound: 50 s played muted, the microphones' level | right length, 100 blocks a second as it should be, every block played; not listened to; a long recording and a call not tried |
| video: H.264, HEVC, VP9 and AV1, 8 and 10 bit, up to 2160p, in hardware | every picture equal to a software decoder's; Photo Booth runs; a long film not watched |
| memory filled for two minutes, 5 GB swapped out, then `clockcheck` again | exact (0 readings outside, 0 traps), 300 programs start, Swift timers on time; macOS ended only the filling program |
| 45 s of deep sleep right after the camera | wakes, clock and timers right, speed as before; a night not tried |

**Known risk:** a program that reads the processor's counter itself and uses the system's ratio is right without the argument and 20 % short with it. We know of no app that does. Apple's VFX library does it in 5 places and Rosetta in two files; what for was not followed up.

## Calls between the cores

When one core gives another work, it sends it an interrupt. Until now that is a shared one (SPI), one number per core. With the switch it is a private one (SGI), made for this purpose.

**Why:** with the shared interrupts all eight cores were woken by each call, not only the one that was meant. The open source of the hypervisor explains that: a shared interrupt that is still listed on a running core makes it call all cores, a private one only its own. The tablet's own copy may differ, but the measurement fits. An old note in the CPU driver said that private ones do not work on this board. They do: every core reached every other, 32 of 32 times.

| Measured on the tablet, 2026-12-31, mean of six runs each | Shared | Private |
|---|---|---|
| one thread wakes the next, middle value | 9.3 us | 4.2 us |
| the same, 99 of 100 are faster than | 31.5 us | 15.3 us |
| wake-ups a second, one at a time | 62,900 | 99,800 |
| wake-ups a second, eight at a time | 472,000 | 555,000 |
| one send | 9.3 us | 3.2 us |
| times a second that a core at rest is disturbed, idle desktop | 10,960 | 3,760 |
| of these without a cause of its own | 7,100 | 150 |
| the same while a list is dragged | 41,000 | 11,000 |

**No real difference** by the rules written down before: missed refreshes in the drag (3.9 against 2.5 %), power at rest (5.02 against 4.94 W) and in the drag (8.99 against 8.64 W). Equal runs lay up to 6.6 points and 16 % apart. No call took longer than 1 ms either way. This was measured with an earlier test kernel, `62eea85c`, and the switch set by hand: two rounds after a start and one after a sleep, in mirrored order.

**What a program notices** (2027-01-01, 8 pairs, both ways in turn, middle values). Therefore they are on by default now:

| Measured | Shared | Private | Better in |
|---|---|---|---|
| two threads that answer each other, there and back | 28.7 us | 17.6 us | 8 of 8 |
| the wait for an empty graphics job | 214 us | 154 us | 8 of 8 |
| the wait for a job with 1,000 small dispatches | 1,353 us | 1,202 us | 8 of 8 |
| starting a small program | 8.30 ms | 8.13 ms | 8 of 8 |
| processor test, one core and eight threads | 1,015 and 6,017 | 1,016 and 6,016 | the same |
| scrolling, four windows behind: compositor, for a picture (mean) | 4.60 ms | 4.38 ms | 8 of 8 |
| the same: refreshes missed (mean) | 3.47 % | 2.97 % | 3 of 8, may be chance |

**The switch by itself,** `kern.tb321fu_ipi_auto=1` (whoever is logged in may set it; 0 after every start, until the plugin sets it at login):

1. Ten seconds later the kernel tests whether every core reaches every other, and switches only if all do. If the moment was bad it tries again after 5 s, three times at most.
2. A sleep always goes back to the shared interrupts. After a full wake it begins again with step 1.
3. **One strike and it is over:** a call that was not taken within 0.5 ms is sent again the old way, everything goes back to the old way, and it stays so until the next start. The switch then reads 2 and refuses a new 1. The longest delay ever seen was 0.17 ms.
4. 0 ends it at once.

`sysctl -n debug.tb321fu_ipi` shows how it goes. **The plugin [Quicker core calls](../apps/tablet-controls/addons/core-calls/README.md)** sets the switch at login. It leaves a mark on the disk first and takes it away after ten good minutes. If the tablet stopped in between, it stays off at the next login and says so. A restart by force in these ten minutes counts as such a stop; `core-calls again` forgets it. Since 2027-01-01 the plugin is on after its installation; who switched it off keeps it off. **The plugin published before that never switched anything on:** its `install.sh` wrote a faulty start file. Running the new `install.sh` repairs it.

**Tried on the tablet with kernel `95e708e74f4687fd`, 2026-12-31:** on; off; a call lost on purpose was found after 499 us, all cores went back, and the switch refused to go on again. A deep sleep of 45 s as in everyday use (image `0a8d2877`): the memory was at rest for 35.0 s, and after the wake the switch went on again by itself after a new test. All as it must be. A deep sleep with the calls on, 2027-01-01, once, as in everyday use and after the camera had run: 45 s by the wake timer, the memory at rest for 34.4 s, Wi-Fi back after 182 ms, no core left busy, and the processor test gave the same as before. The repaired plugin runs on the tablet: after a restart it switches the calls on by itself, seen several times. Not tried: days of use.

## Memory
- The memory outside the loader's window is adopted page by page (`patches/xnu-12377/tb321fu-memory-outside.patch`). Those pages must count as
  DRAM in `is_dram_addr`: otherwise write-combined buffers, which every window has, are mapped as device memory and apps die with
  `EXC_ARM_DA_ALIGN` in `memset`. Ordinary memory tests do not show it, `tests/gpu/surfclear.m` does.
- The kernel was sized like an iPad's: programs were stopped, smallest first, when compressed memory reached the size of the real memory, with
  most of the swap still free. `tb321fu-mac-compressor.patch` gives it a Mac's sizes (4 times the memory, 32 GB of swap) and stops only the
  largest program, and only when compressor and swap are really full.

## Faults found on the way, useful for other ports

- **macOS's power service hangs for good some time after the start (all versions up to `ee9c4e47`).** Worth a look in every port that uses UniXNU's kernel.
  - *What you see:* everything is well at first. Later, mostly within 30 to 90 minutes, `pmset -g batt` never returns, the battery display stands still, and Screen Sharing may time out. Nothing crashes, and the log says nothing at that moment. Only a restart helps, until the next time.
  - *Why:* the kernel refuses two of Apple's services on purpose, `mobileactivationd` (there is no Secure Enclave that could prove who the device is) and `cryptexd`: boot argument `deny-exec`, with both as its default. `launchd` then tries each of them again every 10 s, and **keeps the requests of everybody who asks them**. Who asks waits for ever. Once an hour `powerd` runs a check that asks `mobileactivationd`, and after that it answers nobody.
  - *Proof* (`ee9c4e47`, 2026-12-30, about 39 minutes after the start, 23 of them in deep sleep, and half a second after the wake): the activity `com.apple.powerd.dofu-monitor`, due every 3600 s, begins at 22:40:32.576; 6 ms later `powerd` opens a connection to `com.apple.mobileactivationd`; its last line in the log is from 22:40:32.607, while the rest of the system goes on writing. `launchd` writes `Service could not initialize: posix_spawn(/usr/libexec/mobileactivationd), error 0x1 - Operation not permitted` every 10 s. We followed one such case to its cause.
  - *Cure:* UniXNU has the answer, a small program `unixnu-absentd`. If it exists at `/private/var/ngpu/bin/unixnu-absentd`, the kernel runs it in place of the refused service (`exec-stand-in`), and it closes each connection at once, so who asks gets "no such service" and goes on. **Our pack script never put it into the image.** Now it does (`lab/pack-metal.sh`), and `scripts/check-tb321fu-payload.py` knows the file. The kernel needed one more change here: `launchd` announces the job as one of the system's own, which only a program on the system volume may be, so our program was refused as well; it is now checked like our other jobs (`patches/xnu-12377/tb321fu-exec-stand-in-launch-type.patch`).
  - *Checked on the tablet* (image `9f34a365`, the same kernel as now): both services answer "refused" after 0.6 ms, and each is started once instead of every 10 s (`tests/ask.c`). Whether the power service still answers after 95 minutes: yes, for 99 minutes. At 00:30:33 its hourly job asked the refused service, had the error after 1 ms (`Failed to get activation state`) and went on.
  - *With an older version:* restart when the battery display stands still.
- **One core was busy for nothing (2026-12-28 to 2026-12-30).** Two devices agree on long runs of packets with small action frames (block ack). Our Wi-Fi driver answers them only while AirDrop's fast path is up. One that came from a
  neighbour while the path was down stayed in the queue, counted as work, and the driver's thread never slept again until the path came up, up to an hour later: 98 % of a core, a warm tablet, battery lost. **It is in every version from
  2026-12-28 up to `505c2367`.** Now such a frame is thrown away after 400 ms and counts as work only while the path is up (`awdl_ba_rx_expire_locked` in `nw_awdl_bridge.c`). On a computer the old code goes round 3,000,000 times a minute,
  the new one 58,824 times, which is its ordinary wait of 1 ms (`tests/wifi-rest`). On the tablet the line `heartbeat ... passes=` now shows it: at most about 27,000 in 30 s.
- **A press of the power button could be lost.** The driver asked macOS for the screen at most once. While the system was still on its way into sleep, or awake with the screen dark, or when nothing said what had woken it, that was too early or
  did not happen at all, and the screen stayed black. Now a press is a wish for the screen: the driver asks every 1.5 s until the screen is on and gives up after 20 s, so that a tablet that cannot light may sleep (`package/power/Tb321fuPowerKey.h`).
  The old code fails 15 of the 33 scenes of `tests/wakepress`, the new one none. `sysctl -n kern.tb321fu_wakes` lists the last eight wakes and who caused them.
- **Fragment functions with `[[early_fragment_tests]]` ran for hidden pixels too.** What they wrote to buffers was then wrong. `patches/nativemetal/0013`, `tests/gpu/ray/early.mm` (112 checks, needs no ray tracing).
- **Buffers made resident by a residency set were forgotten after a long command buffer was split.** `patches/nativemetal/0014`.
- **Photos had no large picture.** An app may set its layer to the formats 552 to 555 (10-bit XR). The driver said it supports them, but made neither the pictures nor the pipelines. Now the layer and the pipeline get the 8-bit formats 80 or 81,
  both together, since a pipeline of one format draws nothing into a picture of another; a texture of such a format is still refused. `patches/nativemetal/0018`, `tests/gpu/xr10-client-probe.m`.
- **The desktop froze for good after one long graphics job.** Every 500 ms the driver looks whether the graphics got on, and it sees only how far the command processor has read. During one long
  job that stands still, so after 1 to 1.5 s a healthy job counted as a hang. The part that should then restart the graphics (`restartHook` in `package/gpu/Metal.cpp`) always answered "unsupported",
  and from then on the driver refused every program. The log shows that the chip finished the "hung" job by itself. Now the command processor is stopped, the way to the memory is emptied, the
  graphics' controller takes the core's power away, and it comes back the way it does after a sleep (`tb321fu_gpu_mend` in `Gpu.cpp`, `cut` in `GpuRest.h`). Only the job that was too long is lost, the others are
  given again; one that finished at the last moment may run twice. On the tablet: jobs meant to last 2500 ms were stopped after 1.06 to 1.26 s, 6 of 6. A second program beside them had 0 of 905 jobs wrong and waited
  1.26 s at most. **Not tested:** a real hang, and the way by force when the controller does not answer. Tool: `tests/gpu/longjob.m`.
- **The tablet never came back from a deep sleep.** The bootloader leaves the clock of the debug trace unit (QDSS) half on. Once all requests for the chip's inner network
  are gone, that network then never returns, without a message. Two messages to the always-on processor, "on" and "off", once per start, cure it. Then two more had to
  be off entirely, not only idle, before the memory could rest: the graphics with their controller, and the PCIe link of Wi-Fi. The whole story, the sequence and a way for
  other tablets: [llm/sleep.md](llm/sleep.md).

- **The tablet froze in the first deep sleep after the camera was used.** Stopping the camera left its power switch, its memory network and its requests on, and it lowered the
  request for the multimedia path to the memory (MM0) that the display lives on. In the sleep that path goes away, and with a network still open on it the chip never came back; the watchdog restarted it.
  Without camera use before, sleeps were good; after camera use it froze both times it was tried; with the cure it came back, each time. The program now switches all of the camera off 4 s after the last picture and leaves
  MM0 alone, and the kernel does the same on the way into a sleep if the program could not (`package/camera/Tb321fuCameraOff.h`). [llm/sleep.md](llm/sleep.md#the-camera-left-on).
- **The rear camera's pictures were two pictures old.** The camera's writer keeps a queue of addresses: on this tablet it is two places behind the one named last, which the program took for the newest. Now the place whose last line has changed is taken. Fixed for both cameras.
- **The GPU stopped the whole tablet.** Reading an area larger than its own cache (about 1.5 MB) at full speed, it took the tablet down within
  seconds, no fault, no message. The queues of the GPU's ports at the memory network (GEM NoC) were not in the order Linux gives them
  (`interconnect/qcom/sm8650.c`): the GPU's page-table walks waited behind its own data. `package/power/Tb321fuSystemCache.cpp` sets them when the GPU
  starts. 30 rounds of the test passed; with the old order put back it stopped at once at the same step.
- **AirDrop was never seen by others.** `bluetoothd` asks a Broadcom chip for its own advertising commands, which this chip lacks, and then holds
  every advertisement back ("Stack is not ready"). `bt_pcie_srs=2 bt-transport-override=3` make it use the standard's extended advertising
  (found by Y700-5th-Gen-macOS and onepluspad-2pro-macos); `Tb321fuBtHciShim.h` then lets the chip answer those commands itself. The Wi-Fi half
  then still missed the other device: a channel switch takes about 30 ms here, half a slot. The driver now listens for a whole round when it knows
  nobody, and tunes in ahead of each slot when it does.
- **AirDrop lost packets and waited.** Two faults of our driver, both on AirDrop's fast link. (1) While that link is up the tablet hears none of the
  other device's timetable frames, so it kept the timetable from before the transfer, often an idle one with 1 to 3 of 16 slots where the Mac really
  used 10. Replies were held back for those few slots, and the transfer stalled. Now a reply goes at once after data was heard, and each slot in which
  data was heard counts as part of the timetable for about three rounds (`nw_awdl_proto_note_heard_slot`). (2) The Mac packs two packets into one radio
  frame (A-MSDU). Both carry the same sequence number and the same Retry bit, and the duplicate check went by these two: of every repeated frame the
  second packet was thrown away. Now only a packet with the same content is dropped (`awdl_rx_sum`). With both cured, and
  the next two as well, 10 of 10 files of 10 MB took 0.5 to 2.8 s.
- **AirDrop at a quarter of its speed.** Two devices agree on sending long runs of packets (A-MPDU) with a block ack offer and its answer (ADDBA), and these
  are action frames. While the fast link was up the firmware's receive filter dropped them (our filter mode 0), so the offer was never answered, and the Mac
  stayed with pairs of packets (A-MSDU): at most about 1900 frames a second instead of 3000 to 7500. Filter mode 8, the ordinary filter plus action frames for
  us, into the ring buffer only, lets them through (`drivers/Ath12kWifi/tools/patches/ath12k-awdl-offers-while-up.patch`). It is on for the first 20 s of each stay and as long as pairs come.
- **AirDrop to a Mac was slow because of a block ack session.** Without a session the chip merges packets by itself, up to 122 in a frame, 4600 to 12200 packets a second. With one it merged none: 709 to 1236 a second.
  So the driver starts without a session, and rebuilds the peer when one appears. That took 10 MB from 9 s to 1.2 s (measured twice with image `20b2facf`).
- **The tablet did not hear a Mac that was there.** Outside its fast stay a Mac is heard on channel 6 only, in slot 8 of its 16. The driver now listens there before a send; a short round takes about a quarter of a second, a whole one 1.4 s.
- **Frames of a Mac on 5 GHz were thrown away whole.** One or two zero bytes follow the last piece, and our reader took that for damage: 44 to 77 frames of a stay lost, 8 to 19 taken. Now such an end is cut off, anything else that
  does not add up is still refused. On the tablet no more frames were refused for it (image `d2304456`). Host test: `tests/extras/awdlspare-test.c`.
- **A press after a pause waited 49 s.** The fast link had been given back after 6 quiet seconds, and only a frame from the other side opened it again. The question went out over single visits, of which a third got lost. Now a waiting frame
  of ours opens the link while a send window is open. Channel 6 and the data channel also take turns now; before, whichever came first kept the radio.
- **After a crash of the Wi-Fi chip every join failed until a restart of the tablet.** Scans worked, so the radio looked healthy. The interface had been closed in the middle of the chip's restart, and then nobody woke the send queues: the
  first frame of each join waited for ever. Two more traps in the same place: one failed attempt to switch the radio on was never repeated, and a flush waited three times 5 s, with the locks held that the chip's restart needs.
  `drivers/Ath12kWifi/tools/patches/ath12k-awdl-chip-restart.patch`, `ath12k-flush-dead-chip.patch`, `nw_mainline.c`. `remote.py set airdrop 99` crashes the chip on purpose.
- **System Settings showed no charge limit and 0 % capacity.** macOS decides once, when `PowerUIAgent` starts, whether a limit is supported; our battery appears some seconds later. `supports-lotx = 1` in the device tree (`board.toml`) answers in
  its place. The agent also keeps its settings in NVRAM, and programs that wrote through `/options` reached an empty device-tree nub that refuses, not the real `IODTNVRAM` (`patches/submodules/ArmDTPlatform.patch`). NVRAM here is memory only
  and lost at a restart; it got more room (6 KiB, `patches/unixnu/nvram-room.patch`). The capacity needs `FeatureFlags` 0x400 in the battery's data, "the gauge knows it itself".
- **AirDrop stood still for 14 to 17 s.** Nothing of ours was acknowledged although the Mac was heard, until the firmware itself reported the peer as lost.
  The driver now rebuilds the peer after 4 lost frames in a row over 1.5 s, if it was heard in the last 2 s, and at most every 3 s. In the ten sends above
  this happened once, and the file arrived.
- **AirDrop found nobody, or showed no question.** Several causes, one after the other; [llm/lessons.md](llm/lessons.md#airdrop) lists them. The one met
  every day: the Mac's `rapportd` keeps its connection to the tablet open after its AirDrop window has closed. If the way there is lost meanwhile, every new
  connection to the same port fails until the tablet has new ports. So the driver ends the tablet's `sharingd`, and macOS starts it again, but only after
  30 s without a single frame of a connection for us, and never while the fast link is up or somebody looks for a recipient on the tablet.
- **A wait of 5 s in `sharingd`, `BlueTool`, Control Center and AirPlay.** `libMobileGestalt` looks for a service named `AppleDiagnosticDataAccessReadOnly`, the
  factory data of a Mac, and waits 5 s when there is none. `package/power/Tb321fuBattery.cpp` publishes an empty one, and the answer comes at once. How
  much sooner things are ready after a start was not measured.
- **Three Safari helpers were refused every 10 s, our own mistake (2026-12-28 to 2026-12-29).** `patches/ufs/0009-tb321fu-internal-disks.patch` keeps
  the disk with Safari (the App cryptex) where the kernel mounted it, at a hidden path, `/System/Volumes/Preboot/Cryptexes/App`. That cured the two
  disks on the desktop, but programs from Apple carry launch constraints, and there `launchd` does not take them for system services. macOS therefore
  refused `SafariBookmarksSyncAgent`, `PasswordBreachAgent` and `guidedbrowsingd`, and tried again every 10 s. Safari itself opened, so nobody noticed.
  `patches/xnu-12377/tb321fu-app-cryptex-services.patch` lets programs that `launchd` starts from this one disk count as system services, but only while
  it is mounted read-only at that path and the storage driver checks its blocks against Apple's hashes. Then all three ran, with no refusal
  (2026-12-29, started from memory). To check: `grep "Launch Constraint Violation (enforcing)"` in the console log.
- **After a USB drive was plugged in, programs were refused the system's own files, our own mistake (2026-12-28 to 2027-01-02).** The same patch, `ufs/0009`, called the built-in system
  disks "internal" and also "Virtual Interface". APFS takes a disk with that second label for a disk image and mounts it as removable (`MNT_REMOVABLE`, `/` and the App cryptex). Nothing
  happens until the first USB drive comes. From then until the next restart the sandbox refuses programs `file-read-data` below `/System`. Seen: Photo Booth ended in Core Image
  (`CI::ProgramNode::create_program_and_arguments`), in 3 of 3 starts, `apsd` ended again and again, at first about every 10 s, `systemsettingsagent` and two Safari helpers ended too. `b1792d56` and `6b009182` have this
  fault; a restart helps until the next drive. Now the patch says only "internal". With a stick plugged in: 0 refusals for system files, no crash, Photo Booth stays open, and the two system disks
  still do not show up on the desktop (2027-01-02, installed since `a09f7479`). To check: `getmntinfo` must not give `MNT_REMOVABLE` (0x200) for `/`, and try programs **after** a USB drive was in, not only before.
- **The two system disks can still stand in the Finder's sidebar,** though the desktop is clean (seen on 2026-12-31): `AppCryptex` holds Safari, `FizzSeedUpdate...SystemCryptex` is a part of the
  running macOS. **Never eject them.** A click with the right button and "Remove from Sidebar" takes them away and does nothing else.
- **USB devices made by programs had a sleeping port.** They hung in the power tree below the root, not below their controller, which therefore
  never woke. `patches/submodules/ArmDTPlatform.patch` attaches each USB device to the nearest controller above it.
- **Two USB-C sockets, one controller.** The device tree has a single USB controller, signal repeater and redriver for both, so only one socket can
  carry data at a time.
- **Divisions of `short`, vanished comparisons.** Mesa's `nir_range_analysis.c` took a negative 16-bit or 8-bit number
  shifted right as positive, and bounded a wrapping product by the constant's largest multiple. `nir_opt_uub.c` tested an
  opcode after it had been rewritten. `patches/unixnu/mesa-upper-bound.patch`.
- **8-bit conversions.** `ir3_cf.c` folded a conversion to 8 bits into an instruction other conversions still read at
  more bits, and judged later uses by what an earlier one wanted. Same patch.
- **Shader cache.** The driver's cache on disk was keyed on a number written by hand, so a fixed driver kept using the
  broken shaders. It now uses the bundle's UUID (`patches/nativemetal/0008`). Before trusting a driver test, set
  `NATIVE_METAL_DISABLE_DISK_CACHE=1`.
- **Buffers over 256 MB.** An Adreno buffer descriptor reaches 2^27 elements, and the driver's elements have 2 bytes: beyond 256 MB
  writes wrapped around to the start of the buffer, without any error. Geekbench's feature matching has a buffer of 573 MB and found 44
  matches, not 180. Kernels with such buffers now use full addresses (`patches/nativemetal/0008`, `tests/gpu/bigbuf.m`).
- **Libraries of ad hoc signed programs.** The kernel's embedded configuration forces library validation on every process, so Python
  or Homebrew programs could not load their own modules. `patches/xnu-12377/tb321fu-library-validation-as-macos.patch`.
- **Scans inside branches.** Mesa parked too few lanes at a second branch out of a block, and the last lane of each group of eight lost
  its part of a prefix sum (`patches/unixnu/mesa-upper-bound.patch`).
- **`write(color, place, level)`** wrote level 0 whatever the level; gradients in compute shaders were shared by four pixels; `bias`
  was dropped outside fragment functions (`tests/gpu/pyrtest.m`).
- **Streaks in icons.** Surfaces redrawn by the processor were not cleaned from its cache before the GPU read them, and
  the other way round (`patches/nativemetal/0006`, `tests/gpu/surftest.m`, `surfback.m`).
- **Early page tables.** The boot code has 16 pages for the first table, enough for 6 GB; with more the kernel stops
  before it can print anything (`patches/xnu-12377/tb321fu-4k-bootstrap.patch`).
- **Assembly.** Apple's arm64 assembler takes `;` as the start of a comment: `"isb; mrs ..."` is only the `isb`.
  `scripts/check-tb321fu-asm.py` looks for it.
- **Interrupt controller.** The hypervisor emulates it: device registers there need plain single loads and stores.
- **Uneven frames.** The scheduler treats all cores alike, but the compositor needs twice as long on the two small ones.
  `tb321fu-fast-cores=1` keeps work off them. Until `52fe4a65` that held for core 0 only up to the first sleep, see [llm/sleep.md](llm/sleep.md#waking). What it brings and costs: [SPEED.md](SPEED.md#the-two-small-cores).
- **App paths.** With the Data volume mounted without its system mark, `/Applications/X.app` resolves to
  `/System/Volumes/Data/Applications/X.app`, and apps with system extensions refuse to run "outside Applications".
  `patches/xnu-12377/tb321fu-data-volume-mark.patch`.
- **Restart with the display's address translation on** ends in the chip's emergency mode (9008, black screen). Volume Down
  and Power held 10 to 20 s leave it. The reset hook now gives the display back first.
- **A pin's address.** This device tree puts the pin controller at 0xf000000, but its pins begin at 0xf100000. A read at the wrong place
  resets the tablet at once.
- **Slow threads.** The scheduler takes all eight cores as equal, so a lone busy thread sat on the fastest one a third to half of the time.
  `patches/xnu-12377/tb321fu-prime-core.patch` moves it there: 97 to 98 %.
- **VideoToolbox.** HEVC is refused unless the decoder's list names `VTDecoderCapabilities`. Do not drain the chip in the middle of a film:
  later pictures break. Closing a session waits for ever for each picture not handed back: UniXNU-baldur's `video-hevc-cancel.md` explains
  why. The driver must return from the `dinv` call at once, hand over what is left, wait until macOS confirmed it, and only then answer
  (`endMain` in `VtHost.cpp`). `tests/video/cancel` shows the hang on a computer.
- **The Data volume's role.** Made without Apple's installer, it has no APFS role. `CacheDelete` then rejects it: the moving wallpaper's
  extension crashes 15 s after each start and the desktop turns grey. `diskutil apfs changeVolumeRole <volume> D` cures it, also on the
  mounted volume. `lab/role` takes the role away again from TWRP, should macOS not start (it did).

### Bounded stitched-library LRU (2027-01-02, host candidate)

Source-bound ASan/UBSan host model: overflow replay 0 hits/64 misses before, 63 hits/1 miss after; 160000 concurrent operations, duplicate replacement, recency, retained lifetime, nil publish, memory pressure and unload pass; no release under modeled lock. Not Objective-C runtime cache telemetry or measured speedup. Keeps the existing 64-entry cache, exact request key and pressure/unload clearing. Promotes hits, replaces the same key without unrelated eviction, and retires the eldest only at capacity. Earlier synthetic native executable reuse gave exact outputs and one req14 for two executions on the old driver, not evidence of the eviction policy. Candidate not linked or run on hardware when this was written; for the tablet see the end of this section.

Host command: `CXX=clang++ python3 tests/gpu/stitched-library-lru-test.py --source "$NM_SOURCE/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm"`, where `NM_SOURCE` is the NativeMetal tree prepared with the pinned upstream patches through this candidate.

**On the tablet (2027-01-02, from memory, installed since `a09f7479`).** 64 libraries made, two new ones, then the 62 that should have stayed: without the patch 60 of 62 were made again (1.63 ms each), with it 0 (0.06 ms). 20 libraries used often among many others: 54 of 160 made again before, 18 after. Requests to the compiler in the whole test 701 before, 418 after. No wrong result, memory the same (9.8 and 9.9 MB), the other graphics tests and the speed the same.

### Scheme-less metallib URLs (2027-01-02, compatibility update)

On the original tablet driver a synthetic 4028-byte metallib loaded through fileURLWithPath:, but the same scheme-less absolute URL returned nil with Cocoa error 256. The maintainer tested PR #17 commit 02d6f20f on their tablet: the scheme-less path loaded and computed the right result. On macOS 27.2 Apple's Metal also accepts a path containing %20, an absolute path with a query or fragment, and a relative path to an existing file in the current directory. Empty and missing paths give errors. This revision uses the URL's nonempty path component alone whenever it is scheme-less and is not already a file URL, leaving existing file and explicit-scheme URL handling unchanged. The nil argument still returns the safer error on this port.

21 source-bound host policy fixtures: 15 mismatches on the unpatched source, 12 on 02d6f20f's stricter policy, zero on the revised patch alone and after the merged 0114 LRU patch. The revised ARM64e frontend object compiles; the updated native probe syntax-checks against a macOS SDK. The revised driver then ran on the tablet (2027-01-02, installed since `a09f7479`): the native probe 10 of 10, with `NATIVE_METAL_RAY_TRACING` and indirect commands tested beside it and no hang or fault. No CoreML placement or performance claim.

Host command: python3 tests/gpu/metallib-url-policy-test.py --source "$NM_SOURCE/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm", with NM_SOURCE at the pinned prepared NativeMetal source. The native fixture copies only a synthetic local metallib into a private directory and checks the author's table, including an existing relative file, without remote URLs or dispatch. Author's native observation: https://github.com/PolCPP/unixnu-y700-gen3/pull/17#issuecomment-8304821580 .
