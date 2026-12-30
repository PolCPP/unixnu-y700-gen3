# Ray tracing tests

For the software ray tracing of `patches/nativemetal` (`0009` to `0011`, `0015`, `0016`). Curves are not in the driver and not tested here.

| Program | What it does | Judge |
|---|---|---|
| `rttest` | one small scene, traced four ways | every triangle tested in double precision on the processor, and a Mac's results |
| `sem` | scenes for the rules of Metal: culling, opacity, masks, limits, any hit, instances, boxes, intersection functions | a Mac's results for a part of the rays; for all rays the same walk in a plain shader, which cannot find a mistake in the walk itself |
| `obj` | refit, copy, compact, heaps, argument buffers, several queries in one kernel, thread numbers of divided dispatches, tables of intersection functions, a million triangles | answers known beforehand |
| `draw` | rays from vertex and fragment functions, and each pixel shaded once although passes are drawn in strips | a kernel with the same rays |
| `early` | `[[early_fragment_tests]]`; **needs no ray tracing** | how often each pixel may run |
| `levels` | instances of instances, and what must end in an error | an exact reference on the processor |
| `motion` | moving triangles, boxes and instances | a reference on the processor that puts everything where it is at the ray's time |

## Build

```sh
tests/gpu/ray/make.sh PATH/TO/NativeMetal /tmp/ray
```

`NativeMetal` is that repository at the commit in `upstream.toml` with all of `patches/nativemetal` applied. `sem` takes the tree builder and the walk from it. The same programs run on a Mac and on the tablet.

## Results of a Mac

They are not included (`sem.ref` has 48 MB). Make them on a Mac whose GPU has ray tracing; ours were made on an M3:

```sh
cd /tmp/ray
./rttest -save rttest.ref
./sem -api -save sem.ref
```

A changed scene or order of scenes needs new ones.

## On the tablet

Copy the seven programs and the two files there, then:

```sh
export NATIVE_METAL_RAY_TRACING=1 NATIVE_METAL_DISABLE_DISK_CACHE=1
./rttest -force -ref rttest.ref
./sem -api -force -ref sem.ref
./sem -force -only million        # a million triangles, not in the file
./obj -force
./draw -force
NATIVE_METAL_RAY_JOB_THREADS=2000 ./draw -force   # the same in many small parts
./levels -force
./motion -force                   # over two minutes; -quick takes half a minute
./early
```

`-force` is needed because the driver goes on saying that it has no ray tracing. Each ends with a line `RESULT` and with 0 when all is right. Without the variable `obj` and `draw` end with 2; `early` does not need it.

On 2026-12-30 with image `ee9c4e47`: `early` 112 checks, `draw` 25, `obj` 77, `levels` 61, `motion` 74, all right; `sem -api` 271,295 rays with 113,388 hits, 0 wrong, 1 at an edge, 41 where the exact calculation agrees with the tablet and not with the Mac; `rttest` right.

**Not on versions up to `33434709`:** a job of more than 1 to 1.5 s freezes the desktop there until a restart. "Longest command buffer" in `sem` is a whole dispatch, which the driver divides into many short jobs.
