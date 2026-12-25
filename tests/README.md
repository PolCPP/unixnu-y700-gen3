# tests

`gpu/`: small programs that compare the tablet's graphics with known answers: `mtfuncs`, `edgefuncs`, `samptest` and `orbtest` write their
results on a Mac (`write`) and compare on the tablet, `clfuncs` checks OpenCL, `surftest` and `surfback` shared surfaces, `memtest` memory,
`citest` Core Image, `clpipe`, `clrefl`, `caps` and `gpu` print what the driver answers.

`gpu/feattest.m` checks itself without a reference: SIMD and quad groups, atomics, uneven grids, ordering, heaps, indirect commands and
texture formats. `morefuncs.m` works like `mtfuncs` for the functions translated last.

`gpu/fuzz/`: `gen.py` and `gen2.py SEED COUNT` write random kernels without undefined behaviour. `cpu.py` runs the same kernels on the
processor, which is the referee when two GPUs disagree. `fuzzrun.m` runs them on a GPU. `shrink.sh`, `steps.py` and
`slice.py` cut a kernel that fails down to the statement at fault.

`gpu/translator/`: the driver's shader translator on a Mac; `ir.sh FILE.metal` prints what becomes of a shader; `sweep.py` tries about 930
small shaders over the whole Metal library and lists those it refuses.

`touch/`: the Touch Test app, and simulated taps on each of its targets.

The storage tests are in `scripts/ufs-cases`.
