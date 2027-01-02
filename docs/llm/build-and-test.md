# Build and test

Building needs an Apple silicon Mac, UniXNU and `uefi-sheng` at the commits in `upstream.toml`, LLVM 22 and files from the tablet. **Without those you can
still run the host tests below**, which is the quickest way to check a change.

## Tests that need only a Mac

From the root of the repository:

```sh
# rules for USB, light, cover, brightness curve
for t in usb usbport usbhub light cover curve; do clang++ -std=c++20 -o /tmp/t tests/extras/$t-test.cpp && /tmp/t || echo "FAILED: $t"; done
# the graphics' speed curve against made-up loads, and fingers spread evenly over the pictures
clang++ -std=c++17 -o /tmp/t tests/extras/gpucurve-test.cpp && /tmp/t | tail -1
clang++ -std=c++20 -O1 -fsanitize=address,undefined -o /tmp/t tests/extras/fingerbeat-test.cpp && /tmp/t | tail -1
# the panel's clock, found from the pictures; then the recording, `beat` and `warm` with the real sources cut out and run here (half a minute)
clang++ -std=c++20 -O1 -fsanitize=address,undefined -o /tmp/t tests/extras/panelbeat-test.cpp && /tmp/t | tail -1
python3 tests/latetrace.py | tail -1
# AirDrop: who is announced, what is announced, when sharingd starts afresh
clang++ -std=c++20 -Ipackage/wifi -Idrivers/Ath12kWifi/include -o /tmp/t tests/extras/awdlnodes-test.cpp && /tmp/t
# AirDrop: frames with spare bytes at the end
clang -std=gnu11 -Idrivers/Ath12kWifi/include -o /tmp/t drivers/Ath12kWifi/src/nw_p2p_awdl.c tests/extras/awdlspare-test.c && /tmp/t
# charge limit and passthrough: rules, a charger that loses and refuses messages, the gate for settings, System Settings' key
clang++ -std=c++17 -o /tmp/t tests/extras/charge-test.cpp && /tmp/t
# the charge limit in a sleep: the driver's own lines, cut out of its source, in a made-up tablet that sleeps (31,223 checks)
sed -n '/^volatile uint32_t gOwnLimit/,/^volatile uint32_t gWoken/p' package/power/Tb321fuBattery.cpp | sed '$d' > /tmp/glue.inc
sed -n '/^        if (__atomic_exchange_n(&gWoken/,/^        if (mode==2) chargeGoing/p' package/power/Tb321fuBattery.cpp > /tmp/step.inc
clang++ -std=c++17 -I/tmp -Ipackage/power -o /tmp/t tests/chargewatch.cpp && /tmp/t | tail -1
# AirDrop: timetable and slots
clang -std=gnu11 -Idrivers/Ath12kWifi/include -o /tmp/t drivers/Ath12kWifi/src/nw_{p2p_awdl,awdl_proto}.c drivers/Ath12kWifi/tests/awdl_proto_test.c && /tmp/t
# deep sleep: graphics, display and storage going down and coming back, against pretended chips; also the graphics cut off after a hang
for t in gpurest screenrest ufspark; do clang++ -std=c++17 -o /tmp/t tests/sleep/$t.cpp && /tmp/t | tail -1 || echo "FAILED: $t"; done
# USB 3: its start and stop with registers that fail. 9 stories
clang++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -Itests/usb3 -o /tmp/t tests/usb3/usb3.cpp && /tmp/t | tail -1
# touch: fingers from two sources
clang++ -std=c++20 -Ipackage/input -o /tmp/t scripts/input-cases/touch-turn-test.cpp && /tmp/t
# login screen's turning, with a made-up sensor and display (also builds the tablet's program)
apps/login-turn/build.sh
# webcam: pictures, life of its two programs, the lens and its motor, the camera off before a sleep, and (only with the sensors' lists of your own tablet) the camera's steps.
# Run it alone: the part "programs" goes by the clock and once failed while many other tests ran
apps/webcam/test/run.sh
# who gets ray tracing: the command. 26 checks
apps/raytracing/test/command.sh | tail -1
# Tablet Controls: installing and undoing in made-up homes
apps/tablet-controls/test/scripts.sh | tail -1
# Touch Keyboard: updating and going back in made-up homes
apps/touch-keyboard/test/update.sh | tail -1
# Touch Keyboard: nothing stays held when a finger's end is never told, and it stands where it belongs. 50 cases, half a minute, shows no window; needs Xcode
apps/touch-keyboard/test/stuck.sh | tail -1
# the clock at 24 MHz: the kernel's own functions. KERNEL is the patched kernel tree of your build; with /usr/lib/dyld also a real signed file, which is only read
mkdir -p /tmp/clock && python3 tests/clock/gen.py KERNEL /tmp/clock && cc -O2 -w -I/tmp/clock -o /tmp/clock/t tests/clock/clocktest.c && /tmp/clock/t /usr/lib/dyld | tail -1
# inline assembly cut short by a semicolon
python3 scripts/check-tb321fu-asm.py package
```

The Wi-Fi driver has its own: see `drivers/Ath12kWifi/AGENTS.md` and `scripts/check-tb321fu-wifi-host.py`. The storage cases in `scripts/ufs-cases` run as
part of the kernel build (`scripts/build-tb321fu-source-storage.py`).

## The lab scripts expect this folder

The scripts in `lab/` are copies. They run from `~/unixnu-tb321fu`, **flat, not in a `lab` folder**, and expect:

```
~/unixnu-tb321fu/
  *.sh *.py              the files of lab/
  ws/device/             this repository
  ws/UniXNU/             UniXNU, with the patches applied by hand
  ws/out/                kernel, trust cache, seeds, add-ons, stage-*/, run-*/
  ws/nmbuild/            build folder of the graphics driver
  uefi-sheng/  bin/  venv/  clangbin/
  out/firmware-*/        built firmware
  keys/unique-chip-id    secret
  tablet/boot_a  tablet/live.dts
  avb/test/data/testkey_rsa4096.pem
```

They read `TB321FU_SERIAL`, `TABLET` (address), `ACCOUNT_FILES` and `PICTURES`. Some call `t.sh`, which is not included: a wrapper that runs one command on
the tablet, such as `ssh YOUR_TABLET "$@"`. The tests in `tests/power`, `tests/camera` and `tests/display` use an `ssh` configuration at
`rsh/conf` with a host named `tab`; write your own.

## Build

| Step | Command | Success looks like |
|---|---|---|
| Firmware | `scripts/build-tb321fu-firmware.py`, options in [PORT-REFERENCE.md](../PORT-REFERENCE.md#build) | its two check scripts pass |
| Kernel | in UniXNU: `./unixnu build kernel -D ../device --os macos-27.3-26C5035r` (`lab/kernel.sh`) | `kernel ok ... check PASS` |
| Graphics driver | `lab/build-metal.sh`: runs the step "Metal bundle" of `.github/workflows/package.yml`, which holds the order of the objects and archives, the flags, the IOGPU stub and the signature. First the steps "NativeMetal" (pin and patches) and "Mesa" (its twelve archives) of the same file | a new code hash |
| Sound plug-in | `scripts/build-tb321fu-audio-hal.py FOLDER` | `trust.json` with the hash |
| Webcam program | `apps/webcam/build.sh` | prints the hash. Build it with the kernel: the two belong together since 2026-12-30 |
| Login screen's turning | `apps/login-turn/build.sh` (in the lab `turn/login`) | prints the hash |
| Add-on, trust cache, image | `lab/pack-metal.sh` | `stage 7p READY` |
| Kernel and image only | `lab/build.sh` | `stage 7p READY` |
| Start menu | `lab/dual.sh` | `dual READY` |

Traps:

- Never run `kernel.sh` twice at the same time: both use the same tree. Do not edit driver files while it runs either.
- `lab/build.sh` makes the everyday image at 120 Hz with the start menu; `lab/run.sh dual` starts it from memory.
- After a change of kernel options, build twice. `kernel.sh` notices and says so.
- `lab/stage.sh` changes `device_tree` in `board.toml` while it runs and puts it back afterwards.
- `lab/pack-metal.sh` starts from `addon-stay.bin`, which `lab/make-addon.py` makes ([addon.md](addon.md)). It needs the built webcam program, the login screen's program, `private-camera/sensors.txt` and the video test program. Without them, take those entries out of your copy.
- `lab/pack-metal.sh` also builds UniXNU's stand-in for the services the kernel refuses (`scripts/absent-service`) and puts it into the add-on. **Leave it in:** without it macOS's power service hangs within the first hours.
- `lab/wifi-build.sh` and `lab/audio-build.sh` compile only that part, to find compiler errors early.
- The package workflow applies `patches/gopframebuffer` and `patches/armcpu`, but not `patches/submodules`, `patches/adreno740` or most of `patches/unixnu`. **The kernel it builds is therefore not the one described in WHAT-WORKS.md**: sleep, for one, is missing.

## Start

```sh
./run.sh 7p 290        # load the image into memory, record the console
./start-macos.sh       # the same, and keep it running
python3 remote.py restart   # end it: back to fastboot
```

Order of stages: `1 2 3 4 4-smp 4b`, then `5a-hc 5a-smmu 5a 5c`, `6a 6b 6c-first 6c`, `7c-first 7c`, `7f-first 7f`, ... `7p-first 7p`. A `-first` stage carries
`data-reset=1` and empties the Data volume. The full table: [PORT-REFERENCE.md](../PORT-REFERENCE.md#stages).

A time given with `remote.py stay N` **replaces** the time left. `stay 5` means: restart in five minutes. It is no connection test.

## Tests on the tablet

`tests/README.md` lists them. The most useful after a change of:

| Change | Run |
|---|---|
| memory | `tests/gpu/surfclear.m`, `tests/gpu/memtest.m` |
| graphics driver | `tests/gpu/all.sh` with `NATIVE_METAL_DISABLE_DISK_CACHE=1`; `translator/sweep.py` on a Mac |
| **every build of the graphics driver** | on the Mac: `python3 tests/gpu/x16.py DRIVER LINK_MAP RUST_ARCHIVE` (the program in the bundle before `strip`, the linker's map, the archive's name). It must end with "0 with a possible loss of x16" |
| `bfloat`, barycentric coordinates, places in a pixel (`0026`) | `tests/gpu/small.mm`: `small bfloat`, `bary`, `places`. `each` is for functions once per sample (`0039`) |
| waiting for jobs (`0027`) | `tests/gpu/waits.mm`: 0 of 180 may end with an error |
| indirect command buffers (`0029`, `0030`, `0032`, `0081`, `0082`) | `tests/gpu/icb.mm`: `off` (starts itself once more with `NATIVE_METAL_INDIRECT_COMMANDS=0`, where none may be created), `errors`, `compute`, `render`. Then `tests/gpu/steps.sh`, which goes from harmless to risky, gives each step 60 s and stops at the first draw that goes wrong. `gpurange` comes before `range50k` and `range200k`: it is the first time the command processor writes a jump itself, and a fault there can hang the graphics. Then `icbdispatch.mm` (53 checks), `icbpatches.mm` (63) and, with `NATIVE_METAL_RAY_TRACING=1`, `icbrays.mm` (22) |
| structures in ray tracing shaders (`0031`, `0033`) | `tests/gpu/as.mm`: `plain`, `chosen`, `kept`, `tables`, `nested`, `sets`, also in `steps.sh`; then the old tests in `tests/gpu/ray` |
| big buffers (`0037`, `0044`) | `tests/gpu/big.mm`: 0 wrong, the first eight group sizes about as fast as each other, the ninth slow |
| tessellation (`0040`) | `tests/gpu/tess.mm`: 48 checks |
| once per sample (`0039`, `0043`) | `tests/gpu/persample.mm`: 28 checks |
| defaults (`0083`, `0095`, `0096`) | `defaults.mm`: `ordinary` and `pictures`, then `long 45 1` and `long 45 2`: the same picture again and again, with a look at the memory |
| more jobs than can be on their way (`0097`, `0100`) | `tests/gpu/inflight.sh`: `new`, `cut` and `two` must be right, in `old`, `oldcut` and `oldtwo` WRONG is expected. About 2 minutes; the picture stands still for 1 to 2 s at a time |
| memory after ended programs (`adreno740/0004`) | on the tablet `ioclasscount IOBufferMemoryDescriptor IOMemoryMap`, then start and end some program that uses Metal ten times, wait 2 s and ask again: the numbers must be as before. Once let it end by itself, once with `kill -9` |
| long rays (`0105` to `0109`, `0112`) | all of `tests/gpu/ray`, as for every change of the walk. With `NATIVE_METAL_RAY_NOTES=4096` no ordinary scene may print more than a few lines |
| the window server's savings (`0098` to `0103`) | scrolling with several windows behind, `steady 2`, the savings off and on in turn with the [switch](switches.md#the-window-servers-savings): `tests/display/late.c` and `late.py` tell the share of missed refreshes and the compositor's time. The windows must not move meanwhile |
| formats, copies, samplers, attachments (`0056` to `0062`, `0065`, `0087`) | `wide.mm` with the name of a section: `copy` 1,704 checks, `sampler` 40, `resolve` 48, `attach` 186, `raster` 15, `stagein` 13, `both` 24. Expected to fail: `vertex` 1 of 53, `device` 4 of 28. It reads the answers of an M3 from `tests/gpu/wide_m3.txt`, which must lie in the folder it starts in |
| layers, clear values, 3D mipmaps (`0066`, `0068`, `0069`, `0085`, `0088`) | `layers.mm` 21, `clears.mm` 97, `volume.mm` 72 |
| reading and writing textures, order in memory (`0072` to `0075`, `0086`) | `rw.mm` 37, `before.mm` 13 |
| raster order, image blocks, tiles (`0049` to `0051`, `0054`) | `order.mm` 33, `block.mm` 42; with `NATIVE_METAL_TILE_SHADING=1` `tile.mm` 36 and `explicit.mm` 6 |
| packed types, fast loading, function tables (`0053`, `0070`, `0071`) | `packs.mm` 34, `io.mm` 32, `tables.mm` 6 |
| ETC2, EAC, ASTC (`0077`) | `blocks.mm`: 658. First `./blocks -w` on an M3 or newer: it writes `blocks_m3.bin` (10 MB, not here), which the tablet needs beside the program |
| results in place, intersection function buffers (`0078`, `0079`, `0091`) | `rays2.mm` with `NATIVE_METAL_RAY_TRACING=1`: 45 |
| what a program hears of a hang (`0084`, `adreno740/0003`) | **Last, with nothing unsaved:** `hang check 20` and beside it `hang 2500`: the long job must end with an error, everything around it and the other program must be right. `hang 30` must not fail |
| Bluetooth after a sleep (`Tb321fuBtRest.h`) | five sleeps of the everyday depth, then the console line `[TB321FU-BT] after sleep N`: the chip must have answered after a few ms. `set btrest 0` is the old way, to compare. Then type on a connected keyboard |
| the charge limit in a sleep (`Tb321fuChargeWatch.h`) | `tests/chargewatch.cpp` on a Mac; on the tablet a limit 2 % above the level, the charger in, a sleep of some minutes; `sysctl -n kern.tb321fu_charge` and `kern.tb321fu_wakes` tell the rest |
| USB hubs | `tests/extras/usbhub-test.cpp` on a Mac (89 checks). On the tablet `usbsee 30` (`tests/usbsee`) says in plain words what hangs on the port while you plug |
| pointers in variables (`0041`, `0047`) | `tests/gpu/pointers.mm`, and once more built with `-DMIXED`. First with `NATIVE_METAL_WATCH=2`: no line may say `OUR FAULT` |
| argument encoders (`0046`) | `tests/gpu/enc.mm` with `NATIVE_METAL_RAY_TRACING=1`: 57 checks, nothing runs on the GPU |
| jobs with rays (`0038`, `0042`) | `tests/gpu/bodies.mm` and `deferred.mm` (15 checks) with `NATIVE_METAL_RAY_TRACING=1`; `NATIVE_METAL_RAY_LOG=1` prints what each part cost |
| which cores work (`Display.cpp`) | `tests/speed.c` with eight threads after a start and again after a deep sleep: the sums must be alike, and `kern.sched_recommended_cores` 252. `tests/join.c` for work that waits for its slowest part |
| graphics restart (`Gpu.cpp`, `GpuRest.h`, `Metal.cpp`) | `tests/sleep/gpurest.cpp` on a Mac. On the tablet, with nothing unsaved: `longjob check 40` and beside it `LONGJOB_LONG=1 longjob run 2500` (`tests/gpu/longjob.m`), then a deep sleep |
| ray tracing | all of `tests/gpu/ray`, see its README |
| who gets ray tracing (`0025`) | `switch` and `apps` of `tests/gpu/ray` on a Mac; on the tablet `apps/raytracing/test/run-tablet.sh` with `answers`, `trace`, `mps`, `heavy` |
| the clock (`tb321fu-timebase-*`) | `tests/clock/clockcheck.c 60` first **without** `tb-clock` (must say 19.2 MHz), then with it (24.0 MHz, 0 outside); again after memory pressure and after a sleep. Then sound, video and Swift timers after an hour of uptime |
| calls between the cores (`ArmCpu.patch`, `Tb321fuIpiAuto.*`) | `sysctl kern.tb321fu_ipi_auto=1`, 12 s later `sysctl -n debug.tb321fu_ipi`: the last line must say `state=on`. For the plugin `apps/tablet-controls/addons/core-calls/test/run.sh` on a Mac. Then 0; then 1 and a sleep: `state=on` again 12 s after the wake. **Last**, while it is on, `kern.tb321fu_ipi=3`: the console says `IPIs go as SPIs again`, the switch reads 2 and 1 is refused until the next start |
| the cover | `tests/extras/cover-test.cpp` on a Mac; then a magnet by hand: near, away, and lying on the glass |
| the ray instruction (`0019`, `0021` to `0024`) | `tests/gpu/ray`: `both` and `sem`, small steps first, with `NATIVE_METAL_RAY_HARDWARE` not set, 1 and 0; `hw.mm` for the first experiment. See the same README and [ray-hardware.md](ray-hardware.md) |
| formats of layers and pipelines (`0018`) | the section on XR10 below, and Photos |
| how jobs are handed over (`0012`) | `tests/gpu/inlinewaiters.cpp` on a computer, then the wait for one job, idle and under load |
| graphics clock, cache, memory network | `tests/power/live.sh`, then `stress.sh`. The version before the fix froze here within seconds |
| the graphics' speed curve | `curve 1` against `curve 2` in turn, never against 0: `tests/display/series.py` for smoothness, `tests/power/consumers.py curve` for power, `tests/power/first.m` for the first job after a rest; `curvelow 145` under load for the freeze |
| video | `tests/video/tb321fu-video-test.m` |
| touch | `tests/touch/check.sh` |
| Wi-Fi driver, AirDrop | `tests/wifi-rest/run.sh` on a computer; on the tablet `passes=` in the console line `heartbeat` |
| kernel, add-on, `deny-exec` | `tests/ask.c`: both services must answer at once. Then **leave the tablet running for 95 minutes** and ask `pmset -g batt`: a fault that comes once an hour shows in no short test |
| power button, wake | `tests/wakepress/run.sh` on a computer (33 scenes); then presses by hand, and `sysctl -n kern.tb321fu_wakes` |
| sleep, camera | use the camera first, then `lab/more.zsh 12 12 600`, then the list "Pass only if" in [sleep.md](sleep.md#6-how-to-measure). `lab/sleeptest.sh` is the older test and does not look at the graphics |
| display | `lab/fps.py`, `lab/frames.py`, `tests/display/drag.sh` |
| who was late, `beat`, `warm` (`Tb321fuTraceRing.h`, `PanelBeat.h`) | `tests/latetrace.py` on a Mac first: does every moment really arrive? Then `tests/display/late.c` on the tablet, `late.py` on the Mac; its first lines say what is missing in the recording |
| storage | `tests/speed.c`, `tests/write.c`, then `tests/crowd.c FILE 20`: 32 threads, more than the storage has places; wrong and failed must be 0. Again after a deep sleep |
| USB drive | `tests/usb/readonly.c` first, so that nothing is written by accident |

The programs `small`, `icb`, `as` and `waits` are built like this, for a Mac and the tablet alike:

```sh
for n in small icb as waits enc pointers big persample bodies deferred tess wide block tile explicit order packs io tables layers clears volume rw before blocks rays2 icbdispatch icbpatches icbrays hang defaults inflight; do clang++ -std=c++20 -O1 -w -include array -fobjc-arc -mmacosx-version-min=26.0 -framework Metal -framework Foundation tests/gpu/$n.mm -o /tmp/$n; done
```

The driver's own host tests in `rust/native-metal-v2-ffi`: 7 of the 34 fail, the same 7 before and after `0097` to `0103`. We did not look into why.

## Pre-link cache check (Linux/WSL or macOS)

When reusing XNU's generated object directory for an offline link, audit every entry in its generated link.filelist before linking. A Mach-O cache can be from an older deployment target even if the paths and filenames look right. Run the read-only check with Python 3.10 or later, passing the actual generated build tree and object directory; use the target in the link rule (the example assumes iOS 27.0 for the arm64e XNU objects):

```sh
python3 scripts/check-tb321fu-link-objects.py --tree "$TREE" --object-dir "$OBJDIR" --platform 2 --version 27.0 \
  --extra-object version.o --extra-object nonlto.o \
  --extra-object lastkerneldataconst.o --extra-object lastkernelconstructor.o
python3 tests/extras/link-objects-test.py
python3 tests/extras/wake-coalescing-test.py --ufs-layout /path/to/ShengUfs/RootTransportLayout.h     # ShengUfs at the pin of upstream.toml; ends with [0, 0, 0, 0]
```

Pass only extra objects actually present in the link rule. Any missing, foreign-tree, malformed, non-arm64e or deployment-mismatched object is a failure; regenerate that cache for the intended target before linking. This check does not build the kernel, validate static archives or replace the kernel/prelink checks. It reads no firmware and requires neither a Mac nor a tablet.

### XR10 fallback (pull request 3)

`patches/nativemetal/0018-xr10-client-fallback.patch`, by ainexur68, with two changes of ours. Apply all numbered NativeMetal patches in order, including 0018. This is a fallback for a client's drawable and pipeline, not exact support of packed XR10 textures: 552 and 554 become BGRA8Unorm (80), 553 and 555 BGRA8Unorm_sRGB (81), and native BGR10A2 (94) stays supported. Arbitrary XR textures stay unsupported.

What we changed in the patch, and why:

- The hooks on QuartzCore's and MetalKit's setters end in a tail call. The driver is built without unwind tables, so an exception from the setter could not pass a frame of ours, and the app ended although it had a handler.
- A format chosen before the layer has a device, and so before this driver is loaded, is replaced when the device is set.

On a computer: `python3 tests/gpu/xr10-fallback-test.py PATH/TO/patched/NativeMetal`.

On the tablet, with the patched driver, from the graphical session:

```sh
clang -fobjc-arc -framework Foundation -framework AppKit -framework Metal -framework MetalKit -framework QuartzCore tests/gpu/xr10-client-probe.m -o /tmp/xr10-client-probe
/tmp/xr10-client-probe
```

It draws a triangle and reads a pixel back: `bf 80 40 ff` for 80 and `e1 bc 89 ff` for 81. Look at Photos and at the desktop as well.
**Done on this tablet on 2026-12-30:** the probe passes, Photos shows a test picture large with 8 of 8 colours exact, and its editor works.
