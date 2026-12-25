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
