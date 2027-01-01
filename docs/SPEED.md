# Speed: what was tried and what it gave

Measured on the tablet on 2026-12-25 and 26. Every part has a switch, `sysctl` as root or `lab/remote.py set NAME=VALUE`
over the USB cable. About 43 s after each start the proven ones turn themselves on (`package/power/Tb321fuExtras.c`); the boot argument
`tb321fu-plain=1` leaves them all off.

| Part | Switch | Before | After | On by itself |
|---|---|---|---|---|
| Reading storage, large | `kern.tb321fu_ufs=1` | 991 MB/s | 3169 MB/s (Android 3787) | yes |
| Reading storage, 4 KB, 16 at once | same | 13410/s | 94083/s (Android 107821) | yes |
| A busy thread on the fastest core | cable name `prime` 1 | a third to half of the time | 97 to 98 % | yes |
| Video: 720p / 1080p / 1080p 10 bit / 4K 10 bit | `kern.tb321fu_video=5` | software only | 416 / 230 / 143 / 43 to 54 pictures a second | yes |
| Light sensor for macOS | `kern.tb321fu_light=2` | none | automatic brightness | yes |
| Processors rest at lower speeds | `debug.tb321fu_cpu=2` | always at the top | work takes 21 to 55 % longer; about 0.16 W less on average of four kinds of load, **no single test sure** (2026-12-31, 8 pairs each). A finer curve was therefore not built | no, it costs speed |
| The compositor stays on the fastest core | cable name `prime` 3 | 37 to 98 late pictures of 119 while a window is dragged at 120 Hz | 0 to 3 | yes, since 2026-12-28 |
| Memory clock | `debug.tb321fu_mem` | already the highest | no speed to gain; what following the work saves is not sure | no |
| Writing storage, several at once | `kern.tb321fu_ufs=3` | 260 to 400 MB/s | 1930 to 1990 MB/s (Android 1982) | yes |
| Shared cache (LLCC) for cores and graphics | cable name `llcc` 15 | never switched on | clear gain, no single figure | yes |
| Graphics at 903 MHz | cable name `gpu` 12 | 834 MHz | clear gain, no single figure | yes |
| Graphics slower at rest (2026-12-31) | `tb-curve=2` or `debug.tb321fu_curve=2` | 903 MHz always, 4.87 W with an idle desktop | 500 MHz at rest, 4.65 W; the same speed under load | yes, since 2026-12-31 05:17 |
| Cores call each other directly (2026-12-31) | `kern.tb321fu_ipi_auto=1` | a thread on another core awake after 9.3 us; 62,900 wake-ups a second one after the other | 4.2 us; 99,800. An empty graphics job 214 -> 154 us (2027-01-01). No sure difference in power or missed refreshes, [all numbers](WHAT-WORKS.md#calls-between-the-cores) | yes, with the plugin Quicker core calls, since 2027-01-01 |
| Compute functions with a buffer above 128 MB (2026-12-31) | graphics patches `0037`, `0044` | 204 ms in our test | 1.2 ms | yes, since 2026-12-31 |
| An empty graphics job (2026-12-31) | graphics patches `0034` to `0047` | 175 us | 117 us. Which patch did it was not looked for; all other graphics figures no slower | yes, since 2026-12-31 |

The shared cache and 903 MHz need the memory network's queue order that the graphics driver sets at the start (`llcc` 130). With the order the firmware leaves,
the graphics stops the whole tablet within seconds. At 95 °C the graphics clock goes down by itself.

The start log prints the chip's grade (`tb321fu chip: ... feature code`). With code 1 Android allows only 720 MHz. The driver does not check this:
on such a tablet use `tb321fu-plain=1` and a lower `tb321fu-gpu-level`.

## How it was checked
- Reading: the driver compares old and new way before it turns on; 5.9 GB of app files gave the same checksum, also after sleep and wake.
- Video: clips decoded by the chip are compared with software picture by picture (`tests/video`); films with jumps in Brave.
- Writing: tested against a model of the controller on a Mac, power cuts included, then on the tablet: every page written by 6 to 8 threads
  compared, 4 GB of app files copied with equal checksums, sleep in the middle of writing. A real power cut was not tried.

- Waking only when somebody waits (2026-12-31, `patches/ufs/0008`): 4 KB reads with 16 threads, three runs each: 82.7, 82.7 and 83.8 thousand a second before, 87.1, 87.4 and 86.3 after.
  A later version with the same storage driver gave 86.9, 86.8 and 87.2, after another start. The old driver was measured after one start only, so the gain is small and not proven to come from the change. Large reads and writes: the same. `tests/crowd.c`: 0 wrong, 0 failed, before, after, and after a deep sleep.
- Storage under load with image `0a8d2877` against `b8ed9ad1` (2026-12-31): 2,975 and 3,053 reads a second, six runs each, the same time after the start. The difference is inside the spread.

## The two small cores

`tb321fu-fast-cores=1` keeps ordinary work on the six fast cores. That gives up a little of the sum and wins wherever equal parts of a job wait for the slowest one (2026-12-31, on the tablet, in the order on, off, off, on):

| Work | Small cores out | Small cores in |
|---|---|---|
| eight equal parts, wait for all, short parts (`tests/join.c`) | 254 rounds a second | 137 |
| the same, long parts | 33 | 23 |
| 64 small parts, wait for all | 89 | 91 |
| sum of eight threads that wait for nobody (`tests/speed.c`) | 5,970 | 6,520 |

So the small cores add up to 9 % to the plain sum. A job cut into eight equal parts is 44 to 86 % faster without them; one cut into many small parts does not care, because the fast cores take more of the parts.

## Tessellation, and the newer defaults

Patches against the same triangles as a ready mesh: [WHAT-WORKS](WHAT-WORKS.md#tessellation). In short, with one sample: 1.7 times as long as the mesh with one division, 0.7 times with 4, 0.3 times with 16. With four samples every pass costs about 3.7 ms more: 10 times as long with one division, 2.6 times with 4, 0.8 times with 16.

Programs that use none of it send the same packets to the graphics with tessellation, functions once per sample and indirect command buffers on or off, and the graphics' time stays within about 1.5 %. In one test small dispatches took 6 % longer with indirect command buffers on, in the best of three runs; the processor's time varied too much to judge. The general speed test of the graphics gives 24 figures within 1 % of the version before (image `b1792d56`, 2027-01-01).

## Video decoder
- Runs at 435 MHz (source 1305 MHz), one step under the fastest, whose voltage is not asked for.
- The limit is one processor copying each finished picture. Handing the chip's memory over directly gave broken pictures upstream.
- Firmware: `vpu33_4v.mbn` from **your own tablet's** `/vendor/firmware`. It is signed by the maker and not included here.
- Levels 1 to 5 climb from reading registers to serving programs. Level 6 is meant for Safari and was not tried.
