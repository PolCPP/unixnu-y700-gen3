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

`gpu/ray/`: ray tracing, curves and the chip's own ray instruction, see its README. `early` there needs no ray tracing.

`gpu/xr10-fallback-test.py`, `gpu/xr10-client-probe.m`: the 8-bit formats that apps get in place of XR10, on a computer and on the tablet; see `docs/llm/build-and-test.md`.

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

`display/`: what a frame costs (`cost.py`, `tally.py`, `names.py` read a sample of WindowServer), `mode.c` changes the display size, `drag.sh`, `finger.sh`
and `pull.py` move a window. `profile.sh` needs the admin password in a file named by `PW`.

`camera/`: raw pictures from all three cameras. `cam.py` sends the steps through `cambench` on the tablet, `take.sh` makes a PNG. They need the
sensors' settings as `private-camera/*.json` from your own tablet, which are not included. Never probe the camera buses with writes.

`mic/mic.c` prints only how loud it is. `airdrop/airsend.m FILE` opens AirDrop's window with a file. `usb/readonly.c` keeps macOS from mounting a drive for writing.

`extras/`: rules for USB, light, cover, the brightness curve, AirDrop's neighbours and its frames with spare bytes, the charge limit; they run on a Mac, see `docs/llm/build-and-test.md`.

`wakepress/run.sh`: the power button and the sleep, the real files on a pretended tablet: 33 scenes, in seconds, on a Mac. Given a folder with older versions it shows where those fail.

`wifi-rest/run.sh`: how often the Wi-Fi driver's thread goes round when nothing is to do, with the real AirDrop code and a pretended clock. It needs the driver's fetched sources, which building the driver leaves behind.

`sleep/`: `gpurest`, `screenrest` and `ufspark` drive the graphics, the display and the storage down and up again against pretended chips, on a Mac, with faults put in. `gpurest` also cuts the graphics off after a hang. `sleep/linux`: the tools that
showed how this tablet's own Linux sleeps and which driver made the difference, all started from memory: see section 9 of `docs/llm/sleep.md`. Parts of it are GPL-2.0-only.
