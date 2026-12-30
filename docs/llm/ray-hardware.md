# The Adreno 750's own ray instruction

What we learned about `ray_intersection` on this chip, for others who write a driver. State of 2026-12-30. It is an **experiment**: right in all our tests and fast, but the driver
does not use it for apps. The code is `patches/nativemetal/0019-hardware-experiment.patch` (`cpp/ray/HARDWARE.md` and `ray_hardware.metal` in it), the test is `tests/gpu/ray/hw.mm`.

The format of the nodes, the packing of the boxes, the meaning of the results and the commands around a dispatch come from **Mesa** (MIT, `src/freedreno/vulkan`: `bvh/tu_bvh_defines.h`,
`bvh/encode.comp`, `tu_nir_lower_ray_query.cc`; Copyright Bas Nieuwenhuizen, Friedrich Vock, Valve Corporation). Keep that notice if you take the code.

## What it does, and what it does not

It tests a ray against **one** node of 64 bytes: up to eight boxes, or one triangle. It follows no pointers. The loop, the stack, the limit of steps, instances and everything else are the shader's work.
A chip can have the unit switched off by a fuse; this tablet's fuse value is 7, and bit 2 means that it is on.

**A node, 16 words:**

| | Leaf (a triangle) | Inner node |
|---|---|---|
| Word 0 | number of the triangle | number of the first child; all children lie next to each other |
| Then | three corners as floats (words 1 to 9), geometry (10), four unused words | from byte 4: the lowest corner of all, as the upper halves of three floats, rounded down; from byte 10: for each of 8 children the lowest x y z and the highest x y z, 8 bits each; bytes 58 to 60: exponents; byte 61: number of children |
| Last word | `1 << 25`; with `1 << 26` as well for "not opaque" | the count above, no leaf bit |

A step of the 8 bits is 2 to the power of (exponent - 134). An unused child has 255 as its lowest and 0 as its highest corner. The root is node 0.

**In:** address of the nodes, node number, origin, nearest and farthest distance, direction, and flags: bits 0 to 3 what of a leaf is still to be looked at (15 at the start), from bit 4 on Vulkan's ray flags, from bit 16 on the mask for instances.

**Out, five words:**

| Word | Leaf | Inner node |
|---|---|---|
| 0 | bit 9 set; bit 4: hit; bits 0 to 3: what is left to look at, 0 means done; bit 12: seen from behind | bits 4 to 7: how many children are hit |
| 1 | number of the triangle | number of the first child |
| 2 | distance | |
| 3 | first barycentric coordinate | the children hit, 3 bits each, **sorted: the nearest highest**, the last one from bit 8 on; bits 0 to 4: where the nearest one is |
| 4 | second barycentric coordinate | |

## Traps

1. **Announce it.** Directly before each dispatch whose shader has the instruction the chip wants `CP_SET_MARKER` with "shader uses ray tracing" (`0x200`).
2. **Empty the cache for nodes** before each such dispatch: wait until idle, `CP_CCHE_INVALIDATE`, then Mesa's sequence for the Adreno 750 (`tu_emit_rt_workaround`: a marker, dummy events, a marker), and wait again. The cache goes by address, and a new process can get the addresses of an old one. "Never use an address twice" is no way out.
3. **Keep constant arguments alive.** We wrote the instruction as a function with a software version. Apple's compiler drops arguments that the software version does not use, or that are always the same, and the instruction then gets whatever is in the register. The flags therefore come from a buffer, and the translator refuses a call with a missing argument.
4. **Do not trust `ir3_info::uses_ray_intersection`** in the version of Mesa we use: `ir3_collect_info` clears it after it was set. Keep your own note.
5. **No node with one child.** Mesa never makes one, the child takes its place. We do the same, so we do not know what the chip would do.
6. **An outer edge.** A ray exactly on the outer edge of a triangle counts as a miss, where our software and Metal's rules allow either. With a single triangle and many rays on its edges the software found 7283 hits and the chip 5428; all of the difference lies where both answers are allowed. Between two triangles that share an edge there was no hole.
7. **A limit in the loop.** Ours ends a ray after 4096 steps, checks each node number before it asks, and counts what is odd. Whether a broken node can stall the chip is not known; we never tried one on purpose.

## Results on the tablet

Image `cc5cec3e`, 2026-12-30, from the smallest step up. Judged by an exact calculation on the processor and by the answers of an Apple M3.

- The new nodes walked in software: 753,796 rays, 0 wrong. That proves nodes and loop before the chip has a part in it.
- One leaf and one inner node with 8 leaves: right. 64 rays met 277 boxes, in the right order, none of the results other than in software.
- The whole walk with the instruction: a small scene with 786,432 rays; 1, 1,000, 65,536 and a million triangles, shared edges, flat triangles and far away ones with 49,152 rays each; rays that end exactly at the triangle with 102. All 0 wrong.

**Speed.** Closest hit, GPU time, the median of five runs, million rays per second. (a) is the walk that programs get today, (b) the new nodes in software, (c) the instruction.

| Triangles, rays | 65,536 rays in one job: (a) | (b) | (c) | 16 jobs of 4,096 rays: (a) | (b) | (c) |
|---|---|---|---|---|---|---|
| 513, parallel | 8.6 | 6.5 | 77 | 2.4 | 4.0 | 21 |
| 513, random | 5.5 | 3.8 | 54 | 1.9 | 2.4 | 15 |
| 1,000, parallel | 7.6 | 7.1 | 83 | 2.7 | 4.1 | 26 |
| 1,000, random | 6.7 | 5.0 | 68 | 2.2 | 3.0 | 21 |
| 65,536, parallel | 2.1 | 1.9 | 28 | 1.1 | 1.2 | 10 |
| 65,536, random | 1.5 | 1.4 | 20 | 0.9 | 0.9 | 8.6 |
| 1,000,000, parallel | 0.73 | 0.80 | 11 | 0.41 | 0.54 | 6.3 |
| 1,000,000, random | 0.54 | 0.61 | 7.9 | 0.29 | 0.42 | 4.5 |

- **Say how many rays a job has.** With only 4,096 every walk is slower, and the ratio between them changes: for a million triangles it looks better for the chip (15.5 against 14.5 times, random rays), for the smaller scenes worse (7.7 to 9.9 against 9.9 to 12.9 times).
- The gain comes from the instruction, not from nodes with eight children: in software those bring little or nothing.
- Making the nodes from a finished structure takes 0.7 ms for 65,536 triangles and about 6 ms for a million.

## What is missing

Instances, bounding boxes, curves, motion, intersection functions, triangles that are not opaque, "any hit" and masks, updates of a structure, fragment functions, indirect dispatches. Each would have to be built around the instruction and compared again.
No battery or clock measurement was made with it.

## Try it

Build and copy `hw` and its file with answers as [tests/gpu/ray/README.md](../../tests/gpu/ray/README.md) says, then go up in small steps and stop at the first error.
