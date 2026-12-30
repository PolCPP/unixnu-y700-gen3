# Ray tracing tests

For the software ray tracing of `patches/nativemetal/0009`: triangles, one level of instances, compute kernels. Boxes and intersection functions are not in the driver yet and not tested here.

| Program | What it does | Judge |
|---|---|---|
| `rttest` | one small scene, traced four ways | every triangle tested in double precision on the processor, and a Mac's results |
| `sem` | 16 scenes for the rules of Metal: culling, opacity, masks, limits, any hit, instances | a Mac's results for every 13th ray; for all rays the same walk in a plain shader, which cannot find a mistake in the walk itself |
| `obj` | refit, copy, compact, heaps, argument buffers, several queries in one kernel, thread numbers of divided dispatches, a million triangles | answers known beforehand |

## Build

```sh
tests/gpu/ray/make.sh PATH/TO/NativeMetal /tmp/ray
```

`NativeMetal` is that repository at the commit in `upstream.toml` with all of `patches/nativemetal` applied. `sem` takes the tree builder and the walk from it. The same programs run on a Mac and on the tablet.

## Results of a Mac

They are not included (`sem.ref` has 24 MB). Make them on a Mac whose GPU has ray tracing; ours were made on an M3:

```sh
cd /tmp/ray
./rttest -save rttest.ref
./sem -api -save sem.ref
```

A changed scene or order of scenes needs new ones.

## On the tablet

Copy the three programs and the two files there, then:

```sh
export NATIVE_METAL_RAY_TRACING=1 NATIVE_METAL_DISABLE_DISK_CACHE=1
./rttest -force -ref rttest.ref
./sem -force -ref sem.ref
./sem -force -only million        # a million triangles, not in the file
./obj -force
```

`-force` is needed because the driver goes on saying that it has no ray tracing. Each ends with a line `RESULT` and with 0 when all is right. Without the variable `obj` ends with 2; the other two were not tried that way.

**Not on versions up to `33434709`:** a job of more than 1 to 1.5 s freezes the desktop there until a restart. "Longest command buffer" in `sem` is a whole dispatch, which the driver divides into many short jobs.
