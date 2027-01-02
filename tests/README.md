# tests

`gpu/`: small programs that compare the tablet's graphics with known answers: `mtfuncs`, `edgefuncs`, `samptest` and `orbtest` write their
results on a Mac (`write`) and compare on the tablet, `clfuncs` checks OpenCL, `surftest` and `surfback` shared surfaces, `memtest` memory,
`citest` Core Image, `clpipe`, `clrefl`, `caps` and `gpu` print what the driver answers.

`gpu/feattest.m` checks itself without a reference: SIMD and quad groups, atomics, uneven grids, ordering, heaps, indirect commands and
texture formats. `morefuncs.m` works like `mtfuncs` for the functions translated last.

More that check themselves: `acctest` (error bounds of the maths functions), `arraytest` (tables and scratch arrays), `bigbuf` (buffers
over 256 MB), `halftest`, `heaptest` (copies right after a kernel), `ptrtest` (pointers as numbers), `pyrtest` (writing every level of a
texture), `orbtest` (a feature matcher, stage by stage). `readtest` (whole coordinates, inside and outside, 33 formats) and `mpstest`
(78 Metal Performance Shaders) take a reference from a Mac, as `mtfuncs`. `all.sh` copies them to the tablet and runs them.

`gpu/longjob.m`: one job of a chosen length, and a second program that looks whether its own results stay right meanwhile. A job of more than 1 to 1.5 s is thrown away and the
graphics start again. **In versions up to `33434709` it freezes the desktop until a restart.**

`ask.c`: for the tablet, changes nothing. Sends an empty question to the two services the kernel refuses (or to the names given) and says what comes back within 3 s; it ends with the number of services that did not answer.
Build: `xcrun clang -arch arm64 -mmacosx-version-min=26.0 -o ask tests/ask.c && codesign -s - -f ask`. Right is "refused" at once.

`clock/`: `clockcheck.c` says on the tablet or a Mac which clock programs see, how fast it is read and whether it keeps time. Started with a low priority its waits come 150 to 200 ms late on a Mac too; it says so, and that is not FAILED. Its exit code is 1 for every FAILED. `clocktest.c` runs the kernel's own functions for the 24 MHz clock on a Mac; `gen.py` cuts them out of the patched kernel sources.

`gpu/ray/`: ray tracing, curves and the chip's own ray instruction, see its README. `early` there needs no ray tracing.

`gpu/xr10-fallback-test.py`, `gpu/xr10-client-probe.m`: the 8-bit formats that apps get in place of XR10, on a computer and on the tablet; see `docs/llm/build-and-test.md`.

`gpu/small.mm` (`bfloat`, barycentric coordinates, places in a pixel), `gpu/waits.mm` (finished jobs must not end with an error) `gpu/icb.mm` (indirect command buffers) and `gpu/as.mm` (ray tracing structures bound, chosen or kept in the shader) know their answers and need no reference; they run on a Mac and on the tablet. `gpu/steps.sh` runs them on the tablet step by step.
More of this kind; all were built and run on an M3 with 0 wrong, too:

- `gpu/enc.mm` (`enc_m3.inc`): argument encoders made from functions, length and alignment as on an M3.
- `gpu/pointers.mm` (`ptr/pointers.inc`): pointers kept in variables, copied in structs and handed to functions, with small and with big buffers. Built with `-DMIXED` (`ptr/mixed.inc`) it is the test `mixed`: device and threadgroup memory through one variable, with 1 and with 16 threads. The sources were written by hand or by `ptr/fuzz.py` and `ptr/fuzzmix.py SEED COUNT`; the right sums come from an M3.
  Each program also runs without optimisation if the library is there: put the text between `METAL(` and `)METAL` of an entry NAME into a file and compile it with `xcrun metal -std=metal3.1 -O0 -o plainNAME.mtlb`, in the folder the test starts in. Without these files that half is left out: 150 and 160 runs in place of 252 and 320.
- `gpu/big.mm`: buffers of more than 128 MB, nine group sizes, with times. `NATIVE_METAL_DISABLE_CS_TPG_SPEC=1` is the old way, to compare.
- `gpu/persample.mm`: fragment functions that run once per sample.
- `gpu/tess.mm`: tessellation.
- `gpu/bodies.mm`: 300 bodies lit from behind, with shadow rays, against the same picture from the processor. `gpu/deferred.mm`: a drawn picture lit by a kernel with shadow rays, every pixel calculated on the processor as well. Both need `NATIVE_METAL_RAY_TRACING=1` on the tablet.
- For the driver patches `0048` to `0096`, each with `-v` for more words: `gpu/wide.mm` (many ordinary uses of Metal, each asked once: which are refused, which are wrong; compares with `wide_m3.txt`), `gpu/defaults.mm` (what had to be proven before three functions could be on by default), `gpu/layers.mm`, `clears.mm`, `volume.mm`, `rw.mm`, `before.mm`, `packs.mm`, `io.mm`, `tables.mm`, `order.mm`, `block.mm`, `icbdispatch.mm`, `icbpatches.mm`, `blocks.mm` (compares with `blocks_m3.bin`, which `./blocks -w` writes on a Mac).
  `gpu/tile.mm` and `explicit.mm` need `NATIVE_METAL_TILE_SHADING=1`, `gpu/rays2.mm` and `icbrays.mm` `NATIVE_METAL_RAY_TRACING=1`. Which patch each belongs to, and how many checks it has: [docs/llm/build-and-test.md](../docs/llm/build-and-test.md#tests-on-the-tablet).
- `gpu/inflight.mm`, with `gpu/inflight.sh` to run it on the tablet: more jobs at once than can be on their way to the graphics, by one program, by four threads and by several programs (driver patches `0097`, `0100`). Every answer is calculated on the processor as well. Right on a Mac, 8 of 8.
- `gpu/hang.mm`: does a program learn that its job hung? `hang 2500` makes such jobs on purpose, `hang check 20` is the other program, whose jobs must stay right. **The picture stands still meanwhile, and versions up to `33434709` freeze.**

`gpu/x16.py`: on a Mac, after each build of the driver: does a rewritten jump lose register x16?

`crowd.c`: 32 threads read and write at random on the storage and check what they read. It writes a file of 512 MB and deletes it.

`join.c`: eight equal parts of work, wait for all, again and again: how many rounds a second? It shows what a slow core costs. 18 s, no file.

`chargewatch.cpp`: on a computer, the charge limit in a sleep: a made-up tablet sleeps, wakes by its timer, loses its charger and its messages. `extras/usbhub-test.cpp`: our rules for hubs, keyboards and mice against made-up devices; Apple's own drivers for them are not in it.

`usbsee/`: for the tablet, changes nothing: says in plain words what hangs on the USB port. `usbsee 30` watches for 30 s.

`gpu/inlinewaiters.cpp`: when the driver lets the waiting program hand its jobs over; on a computer, with the header from the patched NativeMetal.

`gpu/cvtest.py` runs 299 OpenCV functions through OpenCL and on the processor; `diff.py` compares its output with a Mac's.

`gpu/fuzz/`: `gen.py` and `gen2.py SEED COUNT` write random kernels without undefined behaviour. `cpu.py` runs the same kernels on the
processor, which is the referee when two GPUs disagree. `fuzzrun.m` runs them on a GPU. `shrink.sh`, `steps.py` and
`slice.py` cut a kernel that fails down to the statement at fault.

`gpu/translator/`: the driver's shader translator on a Mac; `ir.sh FILE.metal` prints what becomes of a shader; `sweep.py` tries about 930
small shaders over the whole Metal library and lists those it refuses.

`touch/`: the Touch Test app, and simulated taps on each of its targets.

`video/`: `make-clips.py` makes eight clips, `tb321fu-video-test` decodes them on the tablet and compares every picture with software.
`browser/`: `brave.sh` opens a throwaway browser on the tablet, `cdp.mjs FILE SECONDS "$(cat play.js)"` plays a film in it with jumps and
counts lost pictures. `clocks/`: memory delay, processor speed and evenness, `chain-android.c` for the same in Android. `write.c`: storage
writes.

`video/checks`, `video/cancel`: the decoder's code on a computer against a made-up chip and a made-up macOS. They expect the folders as they
were in the lab. `3d/scene.m`: six SceneKit scenes, pictures and speed. `3d/web.html`: `run()` draws with WebGL and WebGPU.

The storage tests are in `scripts/ufs-cases`.

`power/`: load for the graphics and cores with checked results. `live.sh` prints each step before it runs, which named the cause of the freeze;
`freeze.sh` and `isolate.sh` repeat it with other settings, `stress.sh` runs longer. **With `llcc 131` they stop the tablet.** They want the
built programs in `~/tools` on the tablet.
`consumers.py` says where the watts go: one part after the other with and without it, in turn, while the battery rests; it puts everything back, also when it is broken off. It runs `watts.sh`, `wifi-alone.sh` and
`bright` on the tablet. `first.m`: what the first job after a pause costs.
Its measurement `calm` is for a change of the graphics driver that is not in this version (`docs/llm/state.md`, problem 16); the driver here refuses the values it sets.

`display/`: what a frame costs (`cost.py`, `tally.py`, `names.py` read a sample of WindowServer), `mode.c` changes the display size, `drag.sh`, `finger.sh`
and `pull.py` move a window. `profile.sh` needs the admin password in a file named by `PW`.
`late.c` records on the tablet the moments between the pictures, `late.py` names for each late one who was late, `series.py` compares two settings in many short rounds in random order and says how large a difference could still hide.
`latetrace.py` (in this folder, on a Mac) checks that every moment of that recording has somebody who writes it, and that `beat` and `warm` act when only pictures and fingers come, as on the tablet.
`series.py` and `consumers.py` expect `remote.py` and your own `t.sh` in `~/unixnu-tb321fu`, see `lab/README.md`. **They move the list on the screen: nobody may touch the tablet meanwhile.**

`camera/`: raw pictures from all three cameras. `cam.py` sends the steps through `cambench` on the tablet, `take.sh` makes a PNG. They need the
sensors' settings as `private-camera/*.json` from your own tablet, which are not included. Never probe the camera buses with writes.

`mic/mic.c` prints only how loud it is. `airdrop/airsend.m FILE` opens AirDrop's window with a file. `usb/readonly.c` keeps macOS from mounting a drive for writing.

`extras/`: rules for USB, light, cover, the brightness curve, AirDrop's neighbours and its frames with spare bytes, the charge limit, the graphics' speed curve, evenly spread fingers and the panel's clock; they run on a Mac, see `docs/llm/build-and-test.md`.

`wakepress/run.sh`: the power button and the sleep, the real files on a pretended tablet: 33 scenes, in seconds, on a Mac. Given a folder with older versions it shows where those fail.

`wifi-rest/run.sh`: how often the Wi-Fi driver's thread goes round when nothing is to do, with the real AirDrop code and a pretended clock. It needs the driver's fetched sources, which building the driver leaves behind.

`sleep/`: `gpurest`, `screenrest` and `ufspark` drive the graphics, the display and the storage down and up again against pretended chips, on a Mac, with faults put in. `gpurest` also cuts the graphics off after a hang. `sleep/linux`: the tools that
showed how this tablet's own Linux sleeps and which driver made the difference, all started from memory: see section 9 of `docs/llm/sleep.md`. Parts of it are GPL-2.0-only.
