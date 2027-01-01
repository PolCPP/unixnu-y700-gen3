# The Adreno 750's own ray instruction

How the driver uses `ray_intersection`, and what we learned about it, for others who write a driver. State of 2026-12-31. **Ray tracing as a whole is off** except in apps the
user chose (`raytracing on NAME`, since `0025`) and in programs started with `NATIVE_METAL_RAY_TRACING=1`. There compute functions use the instruction by themselves.

| Patch in `patches/nativemetal` | What it does |
|---|---|
| `0019-hardware-experiment` | the first experiment, with its own small walk; its test is `tests/gpu/ray/hw.mm` |
| `0021-ray-instruction` | the driver's own walk asks the instruction: triangles |
| `0022-ray-instruction-instances` | instances, instances of instances, bounding boxes |
| `0023-ray-registers-and-indirect` | cures programs that ran out of registers, and indirect dispatches that were refused |
| `0024-ray-instruction-by-default` | boxes by the instruction without a second switch |

More about the inside: `cpp/ray/HARDWARE.md` in the patched NativeMetal.

The format of the nodes, the packing of the boxes, the meaning of the results and the commands around a dispatch come from **Mesa** (MIT, `src/freedreno/vulkan`: `bvh/tu_bvh_defines.h`,
`bvh/encode.comp`, `tu_nir_lower_ray_query.cc`; Copyright Bas Nieuwenhuizen, Friedrich Vock, Valve Corporation). Keep that notice if you take the code.

## What it does, and what it does not

It tests a ray against **one** node of 64 bytes: up to eight boxes, or one triangle. It follows no pointers. The loop, the stack, the limit of steps, instances and everything else are the shader's work.
A chip can have the unit switched off by a fuse; this tablet's fuse value is 7, and bit 2 means that it is on. **Our driver cannot read the fuse** (it is a library inside each program), so it goes
by the number of the chip: Adreno 750 yes, everything else no. On an Adreno 750 without the unit nobody has tried it; set `NATIVE_METAL_RAY_HARDWARE=0` there.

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

## The switch

Only together with `NATIVE_METAL_RAY_TRACING=1`:

| `NATIVE_METAL_RAY_HARDWARE` | |
|---|---|
| not set, or `2` | boxes by the instruction, triangles by our own test. The default |
| `1` | boxes and triangles by the instruction. Needs much more memory (64 bytes more for each triangle), and is not faster over all our scenes |
| `0`, or anything else | all in software |

## What goes by the instruction, and what stays in software

By the instruction, in compute functions: structures of triangles, of bounding boxes and of instances, nested ones too; closest and any hit, masks, culling, opacity, intersection functions, `intersection_query`,
refits, copies, indirect dispatches. The instruction only finds boxes (and triangles); instances, masks and rules are the shader's work.

In software:

- rays from **vertex and fragment functions**
- **motion**, and every function whose tags speak of motion
- **curves**
- the upper level of a structure with more than 4,096 instances (what is in the instances goes by the instruction)
- structures smaller than 1e-8 or larger than 1e10, and rays of extreme length
- every chip but the Adreno 750

An app cannot tell which way a ray went, except by time.

## Traps

1. **Announce it.** Directly before each dispatch whose shader has the instruction the chip wants `CP_SET_MARKER` with "shader uses ray tracing" (`0x200`).
2. **Empty the cache for nodes** before each such dispatch: wait until idle, `CP_CCHE_INVALIDATE`, then Mesa's sequence for the Adreno 750 (`tu_emit_rt_workaround`: a marker, dummy events, a marker), and wait again. The cache goes by address, and a new process can get the addresses of an old one. "Never use an address twice" is no way out.
3. **Keep constant arguments alive.** We wrote the instruction as a function with a software version. Apple's compiler drops arguments that the software version does not use, or that are always the same, and the instruction then gets whatever is in the register. The flags therefore come from a buffer, and the translator refuses a call with a missing argument.
4. **Do not trust `ir3_info::uses_ray_intersection`** in the version of Mesa we use: `ir3_collect_info` clears it after it was set. Keep your own note.
5. **No node with one child.** Mesa never makes one, the child takes its place. We do the same, so we do not know what the chip would do.
6. **An outer edge.** A ray exactly on the outer edge of a triangle counts as a miss, where our software and Metal's rules allow either. With a single triangle and many rays on its edges the software found 7283 hits and the chip 5428; all of the difference lies where both answers are allowed. Between two triangles that share an edge there was no hole.
7. **A limit in the loop.** Ours ends a ray after 16,384 steps (`0112`; 65,536 before `0109`; the experiment: 4,096), checks each node number before it asks, and counts what is odd. Whether a broken node can stall the chip is not known; we never tried one on purpose.
8. **Look at the registers before you blame the nodes.** The first full version was up to 40 times *slower* than software in some programs, though its answers were right. The walk needs few registers, but values that only some rays set
   kept theirs from one round of the loop to the next, and the program wrote to memory and read back in every step. Look for `stp` and `ldp` inside the loops of the machine code. The software walk gained from the same patch (`0023`): the GPU time of our main test
   without the instruction went from 44 s to 5.5 s.
9. **Smaller jobs do not always help.** 64 rays are the least we give to a job, and it takes as long as its slowest ray. See the known limit below.

## Results on the tablet

### The driver

Image `cf60bb6a` (test version, patches up to `0023`), 2026-12-31, with `NATIVE_METAL_RAY_HARDWARE` at 1, 2 and 0 each. All answers right. One check of `both` still counts as failed, because one job took too long (see "Known limit"):

| Test | |
|---|---|
| `sem` | 271,295 rays, 0 wrong |
| `both`, the same rays both ways in one program, and against an exact calculation (only with 1 and 2) | 213 checks, 1,126,400 rays, no ray different; 212 checks passed, one was too slow |
| `obj` 74, `levels` 61, `motion` 74, `curves` 82, `draw` 25 checks, `rttest` | all right |

`0024` only changes what happens when `NATIVE_METAL_RAY_HARDWARE` is not set; shaders, commands and nodes are byte for byte those of `2` with `0023`. On the tablet without the variable (image `26e049b6`): `both` (its first 18 scenes, 0 to 17) 90 checks, 0 wrong; `sem` 271,295 rays, 0 wrong, all 860 jobs by the chip; `obj` 74 checks, 0 wrong. With the variable at 0, and at a value that nobody knows, everything went in software, as it must.
Which value means what was checked on a computer with the driver's own function (`switch`, 22 values).

**Speed.** GPU time, the same programs, each way in a process of its own:

| Scenes | Software | `1` | `2` (default) | `2` against software |
|---|---|---|---|---|
| `sem`, all scenes together (30 small ones and the next) | 5,511 ms | 2,670 ms | 2,583 ms | 2.1 times as fast |
| `sem -only 100000`: one structure of 100,000 triangles, three runs | 562 to 569 ms | 150 to 156 ms | 162 to 165 ms | 3.5 times as fast |

- By scene, `2` against software: 1.5 to 2.3 times as fast in most, 3.5 with 100,000 triangles, 4 in one with instances, and about the same or slower in the tiniest.
- **Very small or easy scenes gain nothing.** A few triangles, or rays that nearly all miss, often take longer by the instruction, up to twice, in one line six times (1 ms became 6 ms). Of the 230 lines over 5 ms in software that our logs hold, none was slower by the instruction.
- `1` is about 8 % faster than `2` in the large scene and about 3 % slower over all.
- No battery or clock measurement was made with it.

**Known limit, of the software way only.** With 3,000 triangles that all reach across the scene, and every hit counted (`both`, number 62), the longest single GPU job takes 103.6 ms in software and 41.5 ms by the instruction. The newer `both` prints the two apart; the older one could not, and called it too slow.
In software 64 rays take 95 ms on average there, and a job cannot be smaller. Motion, curves, vertex and fragment functions still go that way. 41.5 ms are five pictures at 120 Hz, too. The kernel restarts the GPU after about a second without progress.

### The first experiment

Image `cc5cec3e`, 2026-12-30: a walk written for this test alone (`0019`), closest hit, opaque triangles, one structure. Judged by an exact calculation on the processor and by the answers of an Apple M3.

- The new nodes walked in software: 753,796 rays, 0 wrong. That proves nodes and loop before the chip has a part in it.
- One leaf and one inner node with 8 leaves: right. 64 rays met 277 boxes, in the right order, none of the results other than in software.
- The whole walk with the instruction: a small scene with 786,432 rays; 1, 1,000, 65,536 and a million triangles, shared edges, flat triangles and far away ones with 49,152 rays each; rays that end exactly at the triangle with 102. All 0 wrong.

**Speed.** Closest hit, GPU time, the median of five runs, million rays per second. (a) is the driver's software walk of that day, (b) the new nodes in software, (c) the instruction.

**Do not read "10 to 15 times" out of this table for the driver.** (c) is a program of 762 instructions that knows opaque triangles and nothing else. The driver's walk for the same question has 2,329, because it also has to look into the header of the structure, choose the way,
and keep Metal's rules. What programs really gain is in the table further up. The figures here show what the instruction itself can do.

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

Motion, curves and rays from vertex and fragment functions by the instruction. The first real app, GravityMark, runs, but very slowly, and with the older, longer limit for a ray the graphics hung in some runs in its first picture, where 50,000 things lie in one pile ([state.md](state.md), problem 6).

## Try it

The driver: `both` and `sem`, small steps first (`-few`, `-only`). The experiment: build and copy `hw` and its file with answers as [tests/gpu/ray/README.md](../../tests/gpu/ray/README.md) says, then go up in small steps and stop at the first error.
