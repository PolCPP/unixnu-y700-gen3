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
| Reading storage, 16 to 256 KB one after the other (2027-01-02) | `kern.tb321fu_ufs_spin`, 60 is the old way | 64 KB in 390 us, 2,500 small files in 1.28 s | 124 us, 0.72 s. [All numbers](#waiting-for-the-storage) | yes, since `a09f7479` |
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
- Waiting for the storage (2027-01-02): 393,216 blocks of 4 KB, each with its own content, read four times by six threads, twice with each setting. Mixed reading and writing with six threads, 16 runs, every block compared with what was written last, 1,080,759 comparisons. 0 wrong, no retry, no lost command. The rule itself and the boot argument are tested on a computer (`tests/UfsWatch.cpp` inside `patches/ufs/0008`).

## Waiting for the storage

A program that reads from the storage has to wait for the answer. The driver first watches the controller and then lets the thread sleep until the interrupt comes. Until now it watched for 60 us, whatever the size. A read of 4 KB is ready by then, a larger one is not. So most reads from 16 KB up went to sleep shortly before their answer came.

Sleeping is dear here. When nothing else runs, the whole processor rests, and right after the wake the core was measured at 472 MHz. A 4 KB read that had to sleep took 243 us, and 124 us while one other core was busy. So the rest is most of the cost. The interrupt and the change of thread are the smaller part.

Now a read is watched for 90 us plus 1 us for each KB, at most 250 us. The old 60 us stay for

- writes, flushes and commands without data,
- more than 6 commands at the controller at once,
- reads above 64 KB while another command is out,
- more than 6 threads that run or want to run,
- the screen switched off,
- a kernel that lacks one of the two functions the driver asks for this (threads, screen).

Measured on the tablet on 2027-01-02, old and new way in turns in the same start, 8 rounds, middle values. Two figures are two starts of the tablet; in the first of them the old driver was set to 250 us for everything.

| | Old way | New way |
|---|---|---|
| one read of 4 KB | 59 and 55 us | 53 and 54 us |
| one read of 16 KB | 171 and 236 us | 84 and 85 us |
| one read of 64 KB | 391 and 388 us | 123 and 124 us |
| one read of 256 KB | 840 and 844 us | 292 and 332 us |
| one page of a mapped file | 308 and 207 us | 96 and 98 us |
| 6 readers of 16 KB at once | 32,300 reads a second | 51,500 |
| 4 readers of 64 KB at once | 17,500 reads a second | 23,100 |
| 2,500 small files, none of them in memory | 1.28 s | 0.72 s |
| Calculator, after its files and the system's libraries were put out of memory | 1.72 s | 1.35 s |

What this means in use: the first start of a program after a long time, and work that reads many files one after the other, get faster. Whatever is still in memory does not change, and that is most of everyday use. Two small programs started right after Calculator gained nothing that could be proven. Five command line programs took 1.01 instead of 1.30 s, but that result is just short of the line we draw for chance (p = 0.016, the line is 0.01).

What it costs: single reads from 16 KB up need 55 to 73 % less processor time than before, because the thread does not have to be put to sleep and woken. Four readers of 64 KB at once need about 10 % more for each read.

Battery: a cost is neither proven nor ruled out. Under 100 mixed reads a second, with the screen on, the whole tablet took 4.96 W the old way and 58 mW more the new way (95 % range -26 to +142 mW, 24 pairs of 40 s, p = 0.17). **This is a second look.** The first 12 pairs gave +62 +- 145 mW, which decided nothing, so 12 more were measured (+54 +- 112 mW) and all 24 taken together. Whoever looks twice must allow for it; the range is then about -37 to +153 mW. So up to about 3 % more under such a load is possible. The processor time of all cores stayed the same, +0.6 +- 20 ms a second.

Why there are limits: with the old driver watching for 250 us in every case, 12 and 16 readers of 16 KB became 10 % slower, and two readers of 64 KB took 12 % of the work from six other threads. With the limits neither loss was seen again. Beside one reader and eight busy threads the others did 2.5 % less work in the middle; that is not proven (p = 0.02).

With the screen off no difference between the old and the new way was found in any size, as intended. Three sleeps of 45 s in the same start left every error counter at 0.

Not measured: the start of the tablet itself, video, heavy paging, and a second start with this version.

To compare: `scripts/tb321fu-remote.py set ufsspin 60` is the old way, `250` the new one. Both can be changed while the system runs.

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
