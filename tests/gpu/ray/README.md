# Ray tracing tests

For the software ray tracing of `patches/nativemetal` (`0009` to `0011`, `0015` to `0017`, `0020`), and for the experiment with the chip's own instruction (`0019`).

| Program | What it does | Judge |
|---|---|---|
| `rttest` | one small scene, traced four ways | every triangle tested in double precision on the processor, and a Mac's results |
| `sem` | scenes for the rules of Metal: culling, opacity, masks, limits, any hit, instances, boxes, intersection functions | a Mac's results for a part of the rays; for all rays the same walk in a plain shader, which cannot find a mistake in the walk itself |
| `obj` | refit, copy, compact, heaps, argument buffers, several queries in one kernel, thread numbers of divided dispatches, tables of intersection functions, a million triangles | answers known beforehand |
| `draw` | rays from vertex and fragment functions, and each pixel shaded once although passes are drawn in strips | a kernel with the same rays |
| `early` | `[[early_fragment_tests]]`; **needs no ray tracing** | how often each pixel may run |
| `levels` | instances of instances, and what must end in an error | an exact reference on the processor |
| `motion` | moving triangles, boxes and instances | a reference on the processor that puts everything where it is at the ray's time |
| `curves` | every basis, round and flat, all ends, joints, limits, what must be refused | a reference on the processor (`curve_ref.h`), and on a Mac also the Mac. 1 of 200 rays of a check may differ, 1 of 2000 of all |
| `hw` | the Adreno 750's own ray instruction, step by step; [what we know about it](../../../docs/llm/ray-hardware.md) | an exact calculation on the processor and a Mac's results |

## Build

```sh
tests/gpu/ray/make.sh PATH/TO/NativeMetal /tmp/ray
```

`NativeMetal` is that repository at the commit in `upstream.toml` with all of `patches/nativemetal` applied. `sem` and `hw` take the tree builder and the walk from it, `hw` also `ray_hardware.metal`. The same programs run on a Mac and on the tablet.

## Results of a Mac

They are not included (`sem.ref` has 48 MB, `hw.ref` 6 MB). Make them on a Mac whose GPU has ray tracing; ours were made on an M3:

```sh
cd /tmp/ray
./rttest -save rttest.ref
./sem -api -save sem.ref
./hw software -save hw.ref
```

A changed scene or order of scenes needs new ones.

## On the tablet

Copy the nine programs and the three files there, then:

```sh
export NATIVE_METAL_RAY_TRACING=1 NATIVE_METAL_DISABLE_DISK_CACHE=1
./rttest -force -ref rttest.ref
./sem -api -force -ref sem.ref                          # the walk that apps get
./sem -api -force -types -few -only one -ref sem.ref    # types known only at run time: the longer walk with curves, one small scene
./sem -api -force -types -few -ref sem.ref              # the same, every scene
./sem -force -only million        # a million triangles, not in the file
./obj -force
./draw -force
NATIVE_METAL_RAY_JOB_THREADS=2000 ./draw -force   # the same in many small parts
./levels -force
./motion -force                   # over two minutes; -quick takes half a minute
./curves -force -quick            # 82 checks; without -quick more rays
./early
```

`-force` is needed because the driver goes on saying that it has no ray tracing. Each ends with a line `RESULT` and with 0 when all is right. Without the variable `obj` and `draw` end with 2; `early` does not need it.

On 2026-12-30 with image `ee9c4e47`: `early` 112 checks, `draw` 25, `obj` 77, `levels` 61, `motion` 74, all right; `sem -api` 271,295 rays with 113,388 hits, 0 wrong, 1 at an edge, 41 where the exact calculation agrees with the tablet and not with the Mac; `rttest` right.

`curves` came later: 71 checks right with image `cc5cec3e` (2026-12-30; the short list of that day, `0017` without `0020`). The programs as they are here, with `0020`: image `31ccadb7`, 2026-12-31: `curves` 82 of 82 checks right, short and full (41 and 74 s); `sem` 271,295 rays, 0 wrong (51 s), and as many again with the geometry types known only at run time, 0 wrong (58 s). On an M3 `curves -quick` had 76 checks right; 146 of 19,415 rays differed, within the limits.

## The chip's own instruction

Only on an Adreno 750. Go up in this order, look at each result, and stop at the first error. Without the second variable `-chip` ends with 2 and the chip is not asked.

```sh
export NATIVE_METAL_RAY_TRACING=1 NATIVE_METAL_DISABLE_DISK_CACHE=1
./hw software -force -ref hw.ref              # the nodes and the loop, without the instruction
./hw leaf -chip -force -ref hw.ref            # must end with 2: not switched on
export NATIVE_METAL_RAY_HARDWARE=1
./hw leaf -chip -force -ref hw.ref            # one triangle
./hw inner -chip -force -ref hw.ref           # one node with eight
for s in small 1 1000 65536 edges flat ends far 1000000; do ./hw $s -chip -force -ref hw.ref || break; done
./hw speed -chip -force -ref hw.ref
```

With image `cc5cec3e` (2026-12-30) all of it was right; the figures are in [ray-hardware.md](../../../docs/llm/ray-hardware.md#results-on-the-tablet).

**Not on versions up to `33434709`:** a job of more than 1 to 1.5 s freezes the desktop there until a restart. "Longest command buffer" in `sem` is a whole dispatch, which the driver divides into many short jobs.
