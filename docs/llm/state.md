# State and open questions

As of **2026-12-26**. For each part see [../WHAT-WORKS.md](../WHAT-WORKS.md); this page is about versions and what is left.

## Two versions

| | Installed on the tablet | Test version |
|---|---|---|
| Source | commit `43224c4` | the present state of `package/`, `patches/`, `drivers/`, `hal/` |
| Since | 2026-12-25 20:07 | built 2026-12-26 13:45, runs from memory since 15:00 |
| Starts | by itself, through the menu in `boot_a` | only over the cable; an ordinary restart brings back the installed one |
| Graphics | 834 MHz | up to 903 MHz, shared cache on |
| Only here | | microphones, front camera, AirDrop, USB 3 host, start screen, brighter slider, cure of the freeze, other display sizes, log of the start before |

## Built, but never seen at work

- `consoleCare()` in `package/usb/Tb321fuUsbWake.cpp`: restarts the USB console by itself. The same steps by hand worked.
- Automatic brightness together with the new slider curve.
- Finding a nearer access point (`nw_mainline_link_check`): needs someone to walk around.
- The order of the memory network's queues after sleep: read it with `remote.py set llcc 129` after a wake.
- Sleep by the cover's magnet: no cover was at hand.

## Not tried

- USB: the other socket, the plug turned round, plugging in a second time, a hub, a keyboard, a start without a computer
- AirDrop again since the radio gives Wi-Fi more time
- FaceTime with the camera
- a power cut while writing; the picture at 180 degrees; running with the charger out and a nearly empty battery
- battery gain of `debug.tb321fu_cpu=2`; video level 6 for Safari
- changing the account's password
- speed of display sizes other than 1280x800, and of `tb321fu-prime=3`
- any other TB321FU than one with 12 GB and 256 GB

## Open problems, by use

1. **Sleep uses about 10 % of the battery an hour.** `package/power/Tb321fuSleep.cpp` only stops the cores; clocks, supplies and memory stay up. Next: find what stays on, then let the chip's own power controller go down. Each test puts the tablet to sleep, so ask first.
2. **Installing the test version.** Waits for the remaining checks above.
3. **AirDrop is slow** (0.45 MB/s): one radio shared in time slots.
4. **Memory delay** is 182 ns, in Android 101 ns. Cause unknown.
5. **Rear camera**: raw pictures only; focus and colours are missing.
6. **Not translated for graphics**: ray tracing, mesh shaders, tessellation and more, see WHAT-WORKS.
7. **Chip grade**: the driver should read the feature code and leave out 903 MHz on a chip of grade 1.
8. **A build that others can repeat**: the package workflow leaves out the patches applied by hand, and the lab scripts are made for one Mac.

## Public since 2026-12-26

- The TB710FU port's owner confirmed BSD-2-Clause-Patent for its board files on 2026-12-27. Still open: `drivers/Ath12kWifi` comes from UniXNU/Ath12kWifi, which has no licence file ([../SOURCES.md](../SOURCES.md)).
- Everything pushed here is public at once, history included. Search for private data before each push.

## Refreshing this repository from the lab

The author's copy script fills this repository from working folders and overwrites `README.md` and `porting.toml` with the older ones from there. After it ran, take these back
from git: `git checkout -- README.md porting.toml lab/args.sh scripts/check-tb321fu-payload.py`, and compare `patches/unixnu`.
