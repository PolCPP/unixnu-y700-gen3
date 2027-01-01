# Deep sleep on an SM8650 under macOS

How this port got from "the cores stop, the rest keeps running" to a sleep in which the memory rests, and how to do the same on another tablet. Written for AI
assistants. State of 2026-12-30.

**Deep sleep works**, and using it needs no special care: every sleep so far with the finished code came back. **Versions up to `9ecf03b7` are not finished in this sense: they freeze after the camera was used** ([below](#the-camera-left-on)). With the kernel of `33434709` (tried as `2453a2e3`) 45 s after camera use were good: memory at rest 34.4 s, no device missing. The version after it, `505c2367`, also slept 45 s after camera use and came back, after six restarts of the graphics. The warning is for **changing** the sleep code or
bringing it to another tablet: read [safety.md](safety.md) first, because a failed experiment ends in a hard restart, and some end only with the buttons.

**Marks used here:** *proven* = shown both ways (with the cause the fault, without it none), or read from a counter. *seen* = it happened, the cause is an assumption. *not tried* = exactly that.

## 1. Result

| | Before | Now |
|---|---|---|
| Processor cores | wait in WFI | all off, state `0x4100c344` (cluster and shared cache too) |
| Memory | 4224 MHz all the time | at rest 77 % of the time, otherwise mostly 547 MHz |
| Display, graphics, storage, Wi-Fi module, sound processor | run on | off or at rest |
| Chip (`aosd`) and main supply (`cxsd`) | never rest | **still never rest**, see section 11 |
| Falling asleep / graphics back / Wi-Fi joined again | | about 7 s / 6 ms / 4 to 16 s, once 15 to 28 s |

Longest sleeps: 6000 s ended by a timer; 16842 s (4 h 40 min) ended by the power button. 15 sleeps with the last two kernels, all good. All of them with the USB cable in. Then two **without** it on the version installed then (2026-12-28), about 30 min and 4 h, both ended by the power button, both good.

With the version of 2026-12-30 (image `9ecf03b7`, from memory, cable in) two more, 60 s and 300 s, both ended by the test timer: the memory rested 46 s and 232 s of them, Wi-Fi joined again, the microphones were initialised, the USB console came back by itself, no panic. A whole night without the cable was not tried with it.

**Battery, cable out:**

| State | Measured | Loss an hour |
|---|---|---|
| Only the cores stop | | about 10 % |
| Cores off, sound at rest, memory slow but awake | 29865 s, 93 to 30 %, 479 mA on average by the gauge | 7.6 % |
| **This state, the memory rests** | 2026-12-28, about 09:42 to 14:14, 96 to 90 %, with a short look at 10:14 (95 %) | **about 1.3 %** |

The last line is one measurement, read from the percentage on the screen. Whole percents allow 1.1 to 1.5 % an hour, so between 5 and 7 times less than the step before. There is no current
for it: after a start from the storage no console reaches the computer. By the capacity of the older sleep (about 63 mAh for one percent) it would be 70 to 100 mA; that is
calculated, not measured.

## 2. The model: who decides that the memory rests

Nobody switches the memory off. An always-on processor (AOP) does it by itself **when no one asks for it any more**. So the work is to find everybody who asks.

1. Each part of the chip (cores, graphics, display, sound DSP, ...) sends requests ("votes") to the AOP through its own **RSC**, a mailbox with slots called TCS.
2. The cores' RSC has *active* slots (sent now), *sleep* slots and *wake* slots. The hardware sends the sleep set by itself when the last core loses power, and the wake set before the first core runs again.
3. When all requests for a bus or a supply are zero, the AOP lets it rest.

What follows from that:

- A part that is only *idle* still asks. The graphics' controller (GMU) alone kept the memory awake here.
- Requests the **boot firmware** made for the cores stay until somebody overwrites them. Nothing in macOS knows about them.
- The wake set is sent before any of your code runs. If something in it hangs, you see a tablet that never came back, and no log.

## 3. What must be true before the memory can rest and come back

In the order in which we found them. Missing one of the first four means **the tablet freezes on the way out**, not on the way in.

| # | Condition | If it is missing | Proof | Code |
|---|---|---|---|---|
| 1 | **The debug trace clock (QDSS) was asked for once and let go again.** The bootloader leaves it half on | the system network (SN0, SN2, SN3) never returns once all its requests were zero, even with a core awake | proven under a bare Linux, both ways | `gpuNotes()` in `package/audio/Tb710fuAdsp.cpp` |
| 2 | **The graphics are off altogether**: controller held, its sequencer asleep, all clocks off, base supply (CX GDSC) off | the memory never comes back. Holding the controller alone, or its clocks alone, is not enough | proven | `package/gpu/GpuRest.h`, `package/power/Tb321fuGraphicsOff.h` |
| 3 | **The Wi-Fi link (PCIe) is down.** A link that is merely up, without traffic, is enough | the memory never comes back | proven | `linkRest()` in `package/wifi/Tb710fuWifiDriver.cpp` |
| 4 | **The waking core finds its reset data in memory**, not only in the cache | panic or an old idle context runs, as the core starts with the MMU off | proven | `patches/xnu-12377/tb321fu-platform-sleep.patch` |
| 5 | The sound DSP sleeps when the requests go: streams closed, clocks released, sensors unsubscribed | the chip stays up; on the OPPO port the DSP hung for good | counter; the hang is OPPO's finding | `tb321fu_audio_rest`, `tb321fu_sensors_rest`, `dspRests()` |
| 6 | The storage link hibernates and the controller's clocks stop | the disk may be lost when supplies go | OPPO's finding | `package/power/Tb321fuUfsPark.h` |
| 7 | The display stops reading: panel asleep, feed stopped, clocks and power domain off | it asks for the memory 120 times a second | counter | `package/power/Tb321fuScreenRest.h` |
| 8 | All remaining bus requests are zero in the sleep set, with the right words in the wake set | the memory stays at its lowest clock instead of resting | counter | `votesWrite()` in `package/power/Tb321fuChipSleep.h` |
| 9 | **The camera is off altogether**: power switch, clocks and its memory network, and MM0 keeps the firmware's word `6232909f` | the tablet never comes back | after camera use 2 of 2 froze, without it good, cured since | `package/camera/Tb321fuCameraOff.h`, `apps/webcam/camera.c` |

The first one is the one nobody would guess. The cure is two messages to the AOP's mailbox (QMP), once per start:

```
{class: clock, res: qdss, val: 1}
{class: clock, res: qdss, val: 0}
```

`val: 0` alone is ignored, because nobody had asked. Linux does this by accident: its trace drivers (`coresight-tmc`) ask for the clock and let go when they load. Boot argument `qdss=1` leaves the two messages out, to show the fault again.

### The camera left on

Found on 2026-12-30, because two sleeps froze and both came after camera use.

- **The fault.** `camera_stop()` stopped the sensor and the writer and nothing else. The camera's power switch stayed on, its memory network stayed open, its requests stayed in force. It also wrote `60000001` to MM0, "a little". The
  display lives on MM0, and the firmware had put `6232909f` there. In the sleep the paths to the memory go away under an open network, and the way out hangs. The watchdog restarted the tablet.
- **The proof.** Without camera use: good. After it: frozen, twice, with images started from memory. With the cure: good after camera use. Image `9ecf03b7` and those before have the same camera program, so they have the fault too; it was not provoked there.
- **The cure, first layer.** The webcam program switches everything off 4 s after the last picture, in the order Qualcomm's own driver has: sensors, receiver and writer; ask the memory network to rest and wait for its yes; clocks;
  power switch; clock source. MM0 is left as it is.
- **Second layer.** The kernel looks on the way into each sleep (`tb321fu_camera_sleep`) and does the same if the camera is still on. With the program ended by `kill -9` in the middle of a picture: `camera: off for the sleep, network at rest in 261 us,
  domain off in 615 us`, and the sleep was good (image `0771f520`). If the camera cannot be switched off, the graphics stay on and the sleep stays a light one.
- **With Photo Booth open** (images `ac4107d6` and `0b3a3662`, both good). In the first: 45 s of deep sleep, the memory at rest for 34.8 s of them, the picture back 283 ms after the wake, no late pictures.
- After a sleep the camera's door answers `ESTALE` until it is opened again, and `ENODEV` while the camera has no power. The program knows both. **Kernel and program belong together.**

`apps/webcam/test/off.c` ends a made-up program at any step and lets the tablet sleep at any moment, some thousand times. The rule for the next driver: **a sleep test counts only if every device was used before it.**

## 4. The sequence

### Falling asleep

macOS goes in two stages. Watch for these lines of `IOPMrootDomain`: `will 0xf->0x9` (programs are asked), then `will 0x9->0x0` (everybody answered, processors go).

| When | Where it runs | What |
|---|---|---|
| `kIOMessageSystemWillSleep` | thread | sensors and sound to rest, note the memory's counters |
| Wi-Fi's own power change | its worker | firmware stopped, link down, module off (`WLAN_EN` low) |
| `will 0x9->0x0` | priority notice, `lastStage()` | graphics: wait for the last job, keep the driver's lock, controller to slumber, hold it, sequencer asleep |
| platform hook, other cores off | boot core, interrupts masked, **no locks, no allocation, no log** | in this order: panel and display off; memory's and shared cache's active requests down; storage parked; graphics' clocks and base supply off; wait until the DSP says it sleeps (at most 1.5 s); write sleep and wake sets; tell the RSC the next wake time |
| last | | PSCI `CPU_SUSPEND` (`0xc4000001`), state `0x4100c344`, with the physical address of the reset entry |

**Do not switch the graphics off at the first notice.** WindowServer still draws then, waits for the graphics, and answers the power daemon only when its limit of 28 s has passed. Falling asleep took 33 s, a second sleep in the same start 208 s. At the last notice it takes 7 s.

### Waking

The reverse, on the boot core before anything else: graphics' supply, clocks and address table registers; take the sleep and wake sets back; storage; interrupt controller's words compared and restored; display. Then in threads: graphics firmware started anew through the driver's own recovery path, before it the graphics' bus limits written again, sound and sensors, Wi-Fi module switched on and its firmware loaded.

**The graphics' bus limits.** Five words of the graphics' bus interface (GBIF: `QSB_SIDE0` to `3`, and the number of requests under way in `CX_CONFIG`) lie in the base supply and are gone after every deep sleep. Linux writes four of them at every start of the core; we wrote them only once, so after the first deep sleep the graphics read large areas 14 to 25 % slower and copied 4 to 6 % slower until the next start. Calculating kept its speed, the memory's clock and the shared cache looked right, and nothing failed, so nobody noticed for three days. Now `restRoad()` in `package/gpu/Gpu.cpp` puts them back and the log counts them: `rest, back in 6 ms … bus limits lost 5`. **Measure the speed after a sleep too, not only after a start.**

**The power button's part.** The interrupt only notes the press as a wish for the screen (`package/power/Tb321fuPowerKey.h`). A thread then asks macOS for the screen, again every 1.5 s until it is on, and gives up after 20 s. That covers a press on the way into sleep, in a dark wake, and after a wake whose cause nobody could tell. If the button was pressed on the way down, the sleep ends by itself after a second ("cut short"). `sysctl -n kern.tb321fu_wakes` shows the last wakes.

**The recommended cores.** With `tb321fu-fast-cores=1` the scheduler is told to use cores 2 to 7. While the tablet falls asleep core 0 is the last one running, so the scheduler lets it take work again as its last resort, and nothing took that back after the wake. `takeSettings()` in `package/Display.cpp` now asks again five times after each deep sleep, at about every tenth look of its loop, because the other cores come back one after the other. The same request twice changes nothing. On the tablet, after 45 s of deep sleep: `kern.sched_recommended_cores` 252, core 0's share of the work 0 % (81 % before the change), eight threads as fast as before the sleep ([state.md](state.md#not-a-slowdown-eight-threads-before-and-after-a-sleep)).

Three things that broke here:

- **Graphics looked dead from the second sleep on** (`gpu: rest, try 1: a fault`, `did NOT come back`), while everything else was fine and the log said "woke". The restart check read an *old* translation fault (FSR `0x402`) of context bank 0. Clear the fault register before you start, then judge. That fault itself is harmless: one stray read at the first table switch after each ring restart.
- **Microphones silent after a sleep:** the SoundWire master kept its old list of devices while the codec was reset. Reset master and codec together.
- **Wi-Fi joined only after 16 s:** macOS asks for a scan at once, was refused as the radio was not on, and waits 10 s to ask again. Keep that request and run it when the radio is ready (`gHeldScan`).

### What the buttons do

The driver is `package/power/Tb321fuButtons.cpp`, on unless `buttons=0`. It tells macOS of the buttons as a small HID device of their own ("Tablet buttons"), which `tb321fu-pointer=1` or `2` starts. What follows is macOS's own doing. The buttons need neither the
sound processor nor Bluetooth: Power and Volume Down come from the power chip's PON block, Volume Up from a pin (GPIO 6) of a second power chip, all over one interrupt (513).

| Button | Screen on | Falling asleep, asleep, or dark |
|---|---|---|
| Power, short | macOS puts the **system** to sleep; it is not just the display. *Measured.* The driver stretches a press to 420 ms, as macOS ignores shorter ones. If macOS has not begun after 1.5 s (seen with the PIN lock's screen), the driver asks for the sleep itself: `macOS did not take the power button, sleeping`. It does not lock by itself: the everyday argument `aks-grace=-1` lets the tablet wake without a password | turns the screen on and is not reported to macOS. *Measured* |
| Power, held about 1.5 s | left to macOS, which should open its question about restart, sleep and shutdown. *From the source, not tested* | as short |
| Power with Volume Down, 10 to 20 s | the hardware restarts into fastboot | the same: the last way out |
| Volume Up, Volume Down | HID keys, macOS changes the volume of the present sound output. Presses by hand reached the driver (`buttons 4` is up, `buttons 8` down). Without a sound output there is nothing to change | only cleared, does not wake. *From the source* |

**Volume Up does nothing?** Look at the line `[TB321FU-BTN] armed: ... pon=533 volup=559 ...` (our numbers). `volup=-1`: the power chip's controller does not give this pin to macOS, and the driver goes on without it. A number there, but no line
`buttons 4` at a press: the pin itself is not set up; we use it as the bootloader leaves it (**a guess**). `buttons 4` appears, but macOS does nothing: it is not the button. `python3 lab/remote.py button volup` makes the press in software and so tells the two halves
apart. The line is printed only for the first 40 interrupts of a start.

**"Sleep" in the menu does nothing?** In this order: `[TB321FU-SLEEP] ready (0)` must be there. If not, the kernel lacks `patches/xnu-12377/tb321fu-platform-sleep.patch` or the sleep part of `patches/submodules/ArmCpu.patch`, as the kernel of the package workflow does.
Then `pmset sleepnow` on the tablet, which asks for the same thing. If `going to sleep` appears but `will 0x9->0x0` does not, `pmset -g log` names who does not answer, and `pmset -g assertions` who keeps the tablet awake. Our record holds many sleeps begun by the button; one from the menu was not noted separately.

**Without the sound processor** (`adsp` missing or its firmware refused) a sleep should still come and go, but the memory stays awake: `votesWrite()` gives up with `requests: -11`. *From the source, not tried.* Leave `tb-sleep=1` out until `trace clock let go` and
the sound processor's `stage=13` are in the log.

## 5. The requests, word by word

RSC of the cores: `0x17a20000`, slots from `+0xd00`, 672 bytes each, 24 per command (this chip's layout; `qcom_rsc_layout` works it out from the version register). Slots 0 to 2 active, 3 and 4 sleep, 5 and 6 wake, 7 fast path. 16 commands in a slot.

A bus command (BCM): bit 30 *commit*, bit 29 *valid*, bits 27..14 average, 13..0 peak. "Nothing" is `0x40000000`: commit without valid.

| Bus | Address | Sleep | Wake |
|---|---|---|---|
| MC0 memory, SH0 shared cache | `50000`, `50004` | nothing | the active word with the peak at its most (`\| 0x3fff`) |
| CE0, SN3, SN0 | `50034`, `5001c`, `50010` | nothing | the active word |
| ACV | `50068` | nothing | `60000001` (a mask, not an amount) |
| SH1, CN0 | `50008`, `50030` | nothing | `60000001` |
| QUP1 | `50040` | nothing | `60004001` |
| MM0, MM1 (only when the display is off) | `50028`, `5002c` | nothing | `6232909f`, `60000001` |
| SN2 | `50018` | nothing | `60003fff` |

That is 12 commands (`requests: 12` in the log). **Read the addresses from the command database** (`0x81c60000`, `qcom_cmd_db_find`) on another chip; they are not the same everywhere.

Rules that cost time:

- Before writing, wait until no active slot is busy, clear `cmd_enable` of the sleep and wake slots and read it back until it is zero.
- The wake set runs in order and each command waits for its answer (`wait_for_cmpl`). Supplies first, then memory, then paths.
- Ask for a high memory speed in the wake set. It is also the proof that the set works: read the memory's clock as the very first thing after the wake. Here `547 MHz before, 4237 after`. **"carried out 0 and 0" in our log is no failure**: these status bits read 0 even when the sets demonstrably ran.
- In the first 120 s after a start the driver refuses the night's requests. Tests before that say "memory NOT down" and mean nothing.
- Linux's exact words (`set order 6`) work as well, and are not needed.

## 6. How to measure

Never judge by "it woke up". Judge by counters, then by every device.

| Question | Source | Good |
|---|---|---|
| Did the cores lose power? | `armcpu_sleep_deep[]`: asked, lost power | equal numbers |
| How long did the cores rest? | shared memory item 631 | about the whole sleep |
| Chip, main supply, memory? | `0x0c3f0000` + `0x4c` + 32 n: count, then sum at `+0x14` | memory more than 0 |
| At which speed was the memory? | same block: `{class: ddr, action: freqsync}`, table from `+0xc0`, 16 bytes each | `rest d4` most of the time |
| Who asks for the memory now? | `{class: ddr, res: drvs_ddr_votes}` (`remote.py set deep 132`) | nobody but the cores |
| Who holds the main supply? | `{class: misc_debug, res: cx_vote}` (`set deep 133`) | |
| Who kept the chip up in the sleep? | recorder `0x0c320000`, `{class: lpm_mon, type: cxpc, ...}` (`set deep 128`, then `131`) | |
| Did the DSP sleep? | shared memory item 606 | above 90 % with the cable out |

A good sleep in our log (the 4 h 40 min one, shortened):

```
[TB321FU-SLEEP] woke by tb321fu power button (reason 1 intid 513) after 16842271 ms; ... cores not off 0
[TB321FU-SLEEP] rested: processors 1 times 16841894 ms, chip 0 times 0 ms, main supply 0 times 0 ms, memory 8804 times 13013492 ms, sound 166855 times 13289687 ms
[TB321FU-SLEEP] rested, requests: 12, ... the memory at 547 MHz before, 4237 after
[TB321FU-SLEEP] the memory since before the sleep: rest d4 13014123 ms, rest d0 3835336 ms, 200 MHz 6168 ms, 547 MHz 3821614 ms, ...
tb321fu supply: storage at rest 0 in 241 us, back 0 in 705 us
tb321fu gpu: rest, back in 6 ms, tries 1, ok, answer 0
TB710FU Wifi: link back in 183 ms, firmware awake (0) after 977 more
```

**Pass only if all of these hold:** `woke by` with the expected reason; memory time above 0; `grep "did NOT come back"` finds nothing; `mic hw init rc=0`; Wi-Fi joined; no `panic`; and the *second and third* sleep of the same start pass too, one of them **after the camera was used**. We once called a ten-minute sleep a success while the picture was frozen.

**See that nobody touches the tablet while it falls asleep.** A touch in that phase wakes it again, without harm: one try ended after 2.5 s that way and did not count. So look for `rest d4` with a time that fits, not only for "it woke".

**Test the everyday depth.** `set deep N` replaces it until the next start. A test that ends with `set deep 0` leaves deep sleep off, and the next one is light and passes for the wrong reason: look for `deep 0:` in the log. `set deep 3` takes the cores' power but lets the memory run (`memory 0 times 0 ms`, seen twice on 2026-12-31). The everyday value is 115.

The missing 23 % is the sound DSP: it wakes about ten times a second with the cable in and 3.5 times without (it also handles charging and the sensors).

Battery: only sleeps **without the cable, an hour or longer, not right after charging**. The console line `battery: over a sleep: N s, X uAh used, Y mA on average` appears after each wake. Awake comparisons drown in noise of about a watt.

### A test, step by step

Everyday image (`tb-sleep=1`, `adsp=2`, `tb321fu-remote=1`), USB cable in, the console being recorded (`lab/run.sh` does), nothing unsaved, nobody touching the tablet. **Always set the timer first.** Up to 20 s the watchdog stays on and restarts a tablet that does not wake; in longer sleeps it is off,
so begin with 12 s.

1. Wait until 150 s after the start. The log must say `[TB321FU-SLEEP] ready (0)`, `tb321fu chip: trace clock let go` and `[TB321FU-SLEEP] deep sleep set`.
2. Use the camera for a moment, if it is built in (section 3, condition 9).
3. One sleep: `python3 lab/remote.py stay 40; python3 lab/remote.py wake 12; python3 lab/remote.py button power`. Several, with the lines that matter: `lab/more.zsh 12 12 45`. That script leaves the timer at 120 s.
4. Then the same with 600 s.
5. Last with the button: `python3 lab/remote.py wake 0`, a short press on the tablet, wait a minute, another short press. `sysctl -n kern.tb321fu_wakes` on the tablet must show in its first wake line `tb321fu power button, screen, slept ... ms`.

Expect, in this order (a sleep of 45 s, 2027-01-01, shortened):

```
[TB321FU-BTN] press 2 from the computer, screen on
[TB321FU-SLEEP] going to sleep, power button ready
[TB321FU-BL] screen off
IOServicePH::kIOMessageSystemCapabilityChange: will 0xf->0x9
IOServicePH::kIOMessageSystemCapabilityChange: will 0x9->0x0
PMRD: tasks suspend
[TB321FU-SLEEP] woke by tb321fu test timer (reason 2 intid 1023) after 45138 ms; sleeps 1, ... cores not off 0 (0), phase 5
[TB321FU-SLEEP] deep 4100c344: asked 1, lost power 1, ... errors 0
[TB321FU-SLEEP] rested: processors 1 times 44754 ms, ... memory 26 times 34446 ms, sound 442 times 35210 ms
[TB321FU-SLEEP] rested, requests: 12, carried out 0 and 0, ... the memory at 547 MHz before, 4237 after
tb321fu gpu: rest, back in 6 ms, tries 1, ok
[TB321FU-SLEEP] the memory since before the sleep: rest d4 34448 ms, ...
[TB321FU-BL] screen on, level 2132
TB710FU Wifi: link back in 182 ms, firmware awake (0) after 962 more
```

| Seen | Means |
|---|---|
| all of the list "Pass only if" above, and the picture moves | pass |
| no line `deep 4100c344:` or `deep 0:` | the light sleep: only the cores waited. A test before, `lab/deeptest.sh` or `set deep 0`, has switched the depth off until the next start, or `deep sleep set` never came. **No pass for deep sleep**, even if all came back |
| `deep 4100c344`, but `memory 0 times 0 ms` and `requests:` below 1 | deep for the cores, the memory stayed awake: `-11` the sound processor did not rest, `-12` the graphics, `-13` the storage |
| `after 2500 ms` instead of the time set | somebody touched it. Does not count |
| fastboot after about 30 to 55 s | it did not wake, and the watchdog did its work: section 8 |

## 7. Doing the same on another tablet

Each step must pass three sleeps in one start before the next. Keep the last good image.

1. **Way back first.** A watchdog that keeps running in short tests, so that a tablet that does not wake restarts by itself; off only in sleeps too long for it. A log that survives that restart. Here: Gunyah's watchdog (30 s), and a page at the end of `ramoops` in which each step writes its number (`tb321fu_screen_trail`).
2. **A test timer** that ends the sleep, and a script that reads the log and decides. No fingers needed: `lab/more.zsh`.
3. **Core off** (`0x40000004`), then **cluster off** (`0x41000044`). The states are in the device tree, `idle-states`, property `arm,psci-suspend-param`. Upstream ArmCpu can do this (`platform-sleep-psci`). Needs condition 4.
4. **Deepest state** (the `llcc-off` one). Only the cores rest more; the counters for memory and chip stay 0. That is normal here.
5. **Sound DSP to rest.** Check item 606.
6. **Ask who holds the memory** (section 6) and switch these parts off one after the other: graphics, display, storage, PCIe. Test each alone **awake** first (off for 3 s and back), then in a sleep.
7. **Send the two QDSS messages** if your bootloader leaves the clock on. Test before the memory: take the three inner roads (SN0, SN2, SN3) to zero for 5 ms *while a core is awake* (`set order 8`, `tb_roads_try`). If that hangs, no sleep can work.
8. **Write the sets with the memory kept** (`set keep 1`), then without. If only the last one freezes, some part is still using it: section 8.
9. **All devices back**, several sleeps in a row, a long one, one ended by the button, one with the button pressed twice. Then wait a few minutes and look whether any core stays busy.
10. **Then** set it by default. Here the boot argument `tb-sleep=1`.

What you can take over: the display, storage and graphics steps are plain headers without system calls, with host tests (`tests/sleep/*.cpp`). Registers differ per chip; the order does not much. The storage sequence and much of the design come from the OPPO Pad Mini port (SM8845P), see [../SOURCES.md](../SOURCES.md).

## 8. When it does not come back

First find out **where** it hangs. Do not change registers before you know.

1. **In or out?** Repeat the freezing sleep with 3, 12 and 20 s. If the restart by the watchdog moves with the length (here always wake time plus 43 s), it slept well and hangs on the way **out**. (`lab/entryorexit.sh`)
2. **Did the core get its reset?** Write a mark with the MMU off as the first act of the reset entry (`armcpu_sleep_mark`). No mark: it hangs in the wake set, before your code.
3. **Which request?** Halve them: `set buses`, `set keep` (`lab/busfind.sh`, `lab/keepfind.sh`).
4. **Beware of the wrong conclusion:** it looked like "SN0 and SN2 together freeze it". In truth any *one* asker on the inner network was enough to survive, and the last one to go made the fault visible. The fault was in none of them.
5. **Does it hang awake as well?** Then it is no sleep fault, and you can test it in seconds.
6. **Get a reference on the same tablet.** That was the turning point: section 9.

| Symptom | Cause here |
|---|---|
| Watchdog restart about 55 s after a 12 s sleep began, no mark | inner network or memory does not return: conditions 1 to 3 |
| Panic in `machine.c` right after the wake | condition 4 |
| Wakes, but memory 0 ms | somebody asks: `set deep 132`; or the test was in the first 120 s |
| "woke", then goes back to sleep by itself | the kernel does not know who woke it; a wake without a user is a dark one |
| A press, but the screen stays dark | `sysctl -n kern.tb321fu_wakes`: `DARK` means macOS was asked and the screen did not come. Versions before the one that has this list could lose a press |
| All is back, but the tablet stays warm | one core busy: compare `passes=` in the Wi-Fi line `heartbeat`, at most about 30,000 in 30 s. See [lessons.md](lessons.md#airdrop) |
| Picture frozen, sound and network fine | graphics restart, see section 4 |
| Everything works, but graphics reading much memory is slower than after a start | bus limits not written again, see "Waking" |
| Falls asleep after 30 s or later | a program or driver does not answer: `pmset -g log`, lines "PM Client Acks" and "Kernel Client Acks" name it. Here WindowServer (our fault) and `AMPLibraryAgent` |
| Second sleep never begins | same place; also a push service's assertion after a dark wake |
| Freezes only on some days, long after good sleeps | a device was used in between: here the camera, condition 9 |
| "It crashed" | it may only sleep: look at the uptime |

## 9. The reference: this tablet's own Linux

The recovery (TWRP, Linux 6.1, root over adb) can sleep with the memory really at rest, on the same chip and firmware. Tools in `tests/sleep/linux`, all started from memory, nothing is written.

1. **A sleep that works, recorded.** `ref5.sh` gives placeholder drivers to devices without one, because Linux keeps the boot requests until every user of a bus has a driver (`sync_state`). `ref3.sh` traces the requests while it sleeps 15 s, `show.py` prints them.
2. **Compare registers.** `peek.py ADDRESS[:COUNT]` reads them through a kprobe. Reading a block without a clock restarts the tablet.
3. **The same try inside Linux.** `module/roads.c` takes the three roads to zero for some milliseconds. It survived in the recovery and froze in macOS, so macOS's start left something undone.
4. **Bare Linux and halving.** `bisect/` starts the tablet's Android kernel with our own tiny `init` and no drivers. The try froze there too. `find.zsh` then loads the first N of 283 drivers and halves: one driver made it safe, `coresight-tmc`, and `qdss.c` reduced it to the two messages.
5. **The whole sleep in bare Linux.** `bisect/nap.cpp` does our sleep there: memory at rest and back. So the requests were right, and something running in macOS had to be the rest of the fault.
6. **The same nap inside macOS** (`package/power/Tb321fuNap.h`, `lab/nap-image.sh`), with parts left out one by one, named Wi-Fi's link and then the graphics.

Traps of that method:

- Image header version 2. With version 4 the bootloader takes `/init` from `init_boot` and starts Android.
- Leave out the drivers that take over watchdog and restart (`qcom-dload-mode`, `gh_virt_wdt`, `qcom_wdt_core`, reboot ones), or a freeze never ends.
- Leaving out one driver can drop a hundred that need it. That gave us one wrong "all drivers freeze" result. Count what really loaded.
- Stop the core's timer before a nap: a pending tick ends it at once.
- `module_layout` and `vermagic` in `glue.in` and `glue.S` belong to this tablet's kernel. Take yours from any of its drivers.

## 10. Ruled out, so that you need not try again

For the freeze when the inner network goes: a missing or late alarm; the timer beside the cores; USB's and storage's clocks and power switches; Wi-Fi; the order and the words of the wake set (ours, Linux's, OPPO's); OS-initiated mode; `SYSTEM_SUSPEND` instead of `CPU_SUSPEND`; the critical clocks Linux keeps on; the urgency registers of the network's doors; GCC `0x52150`; traffic on the network (its clock stands still in both systems).

For the freeze when the memory goes: keeping SH0; the USB console; all the other buses; again the wake words.

Not needed for what works now: `set order` other than 0, `set supply` beyond 65, OS-initiated mode, a next-wake time in the RSC for sleeps without an alarm.

## 11. Open

- **Battery current** from the gauge for this state, over a whole night. So far there are only the whole percents of one sleep (section 1).
- **Main supplies** (cx, mx) and the crystal (xo). With the memory awake, letting them go (`supply 29`) passed a 12 s sleep each. **With the memory at rest (`supply 85`) the tablet did not come back within ten minutes, and the watchdog did not restart it.** Do not try it without somebody at the buttons. It would be the way to `cxsd` and `aosd`.
- The sound DSP's ten wakes a second.
- **A scan on the way down** kept macOS waiting: 3 of 28 sleeps were slow, once 15.8 s ("AirPort configd plug-in is slow"). Our Wi-Fi driver kept a scan asked for while the radio goes down until the wake. In the source it is now answered after 250 ms with
  the networks already known (`scan N while falling asleep: answered with what is held`), and the real scan follows at the wake. Three sleeps with it took 6.2, 6.6 and 6.2 s, and all three had such a scan. Few, so keep watching.
- **A charge limit during sleep.** A pause that holds when the tablet falls asleep stays (from 20 % up; `set asleep 0` lets it charge). A limit that is not reached yet is watched since `kern.tb321fu_charge_watch` (1 by default, only with a limit set): the timer wakes the tablet dark, the level is read, and it sleeps again. One look took 11.6 s. Open: a charger plugged in during the sleep is not noticed (mode 2 should, never tried); what a night with a limit costs; why a look takes as long as it does.
- Only the power button and the cover's sensor are armed as wake sources, plus the test timer. macOS's own scheduled wakes are not. Bluetooth's chip answers 1 to 4 ms after a deep sleep (14 of 14); typing on a keyboard right after one is not tried. Sleep and wake by a magnet work (2026-12-31, the longest 98 s); a real cover is not tried.
- The graphics' own idle power saving (IFPC) is never on, also awake.

## 12. Switches

Everyday: boot argument `tb-sleep=1`. It sets, once the parts are up, `alarm 25, buses 2, supply 65, gpurest 1, screen 5, deep 115` (`bestSleep()` in `package/power/Tb321fuSleep.cpp`); the log then says `deep sleep set`. Without it a sleep only stops the cores.

By hand over the cable, `python3 lab/remote.py set NAME VALUE`, values add up:

| Name | Values |
|---|---|
| `deep` | place 0 wait, 1 core, 2 cluster, 3 deepest; +8 OS-initiated; +16 sound and sensors rest; +32 memory and inner paths; +64 SH1 CN0 QUP1. 128 to 131 the recorder, 132 who asks for the memory, 133 who holds the main supply |
| `supply` | 1 storage; 2 PCIe's own request; 4 cx; 16 mx; 8 xo; 32 PHY's slow clock; 64 the other buses; 128 USB console lets go. **Leave 4, 8 and 16 alone** |
| `buses` | which of the others: 1 SN1 SN5, 2 SN2, 4 SN4, 8 IP0, 16 QUP0 2 3, 32 CO0, 64 CN1 |
| `keep` | stays in a sleep: 1 MC0, 2 SH0, 4 CE0, 8 SN3, 16 SN0, 32 ACV, 64 SH1, 128 CN0 |
| `alarm` | 1 the power chip's clock also ends a test, 2 it alone; 4 OPPO's wake words; 8 not the timer beside the cores; 16 the display's supplies stay; 64 the memory is still asked for; 128 same order in both sets |
| `screen` | 0 to 5: panel and feed, clocks, power domain, its paths, its supplies. 129 step 1 for 3 s awake, 255 log all registers |
| `gpurest` | 1 in sleeps; 128 + S: now, awake, for S seconds. 160 and 161 are tests of the restart after a hang, see [switches.md](switches.md#cable-switches) |
| `btrest` | Bluetooth's serial port: 1 everyday, put to rest in order and set up anew after the wake; 0 as before; 2 a test |
| `watch` | the charge limit in a sleep: 0, 1 everyday, 2 never tried |
| `order` | 0 everyday; 8 the three roads off for 5 ms awake; others are tests |
| `night` | what a sleep turns down beside: 1 memory, 2 shared cache, 4 graphics, 8 paths, 16 picture; 255 looks and logs |

`remote.py wake N` ends each following sleep after N seconds. **Set it to 0 before a real one.** `remote.py button power` presses the button.

Boot arguments for tests: `wifi-link-rest=0, 1, 2` (2: module off, the default; with 1 the link did not train again), `qdss=1` (brings the first fault back), `tb-nap`, `tb-rest`, `tb-gpu`, `tb-link` (see `Tb321fuNap.h`), `platform-sleep-psci=STATE`.
