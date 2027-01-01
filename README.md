# macOS on the Lenovo Legion Tab Y700 Gen 3

This project starts macOS 27.3 on an Android tablet, the Lenovo Legion Tab Y700 Gen 3 (TB321FU, "kirby"). Android can stay beside it: a menu at power-on lets you choose.

## Before you start

**Your tablet must be rooted.** That means two things: the bootloader is unlocked, and you have root access, so that the needed files can be read
from it. Unlocking erases everything on the tablet, so make a backup first.

**The easiest way is to let an AI assistant do it.** There are many steps, and most of this project was made that way. Use one that can run
commands on your computer, such as Claude Code or Codex. Connect the tablet with a USB cable and tell it:

```text
Install macOS on my Lenovo Legion Tab Y700 Gen 3 (TB321FU) with this repository:
https://github.com/PolCPP/unixnu-y700-gen3
Read AGENTS.md, docs/llm/safety.md and docs/INSTALL.md first. Check that my tablet is the right
model and that it is rooted. Help me make a backup before anything else, and check it.
Explain each step that writes to the tablet, and wait for my yes before you do it.
```

The assistant can make mistakes too. Read what it asks before you say yes, and keep the backup on another device.

> [!WARNING]
> **There is no ready-made image to download, and there will not be one here.** An image holds Apple's system and Lenovo's firmware, which nobody
> here may give away. You build it yourself, from files of your own. The scripts in `lab/` were written for one Mac and one tablet, and you will
> have to adapt them. This is a project for people who are at ease with kernels, partitions and a tablet that sometimes does not start.

## What works

| Works | Does not work or was not tried |
|---|---|
| Desktop, all 8 cores, 11.1 GB of memory | Graphics features that are missing: mesh shaders, the 10-bit "XR" picture formats, Metal 4. Tile shading works in our tests and is off by default. [The list](docs/WHAT-WORKS.md#known-faults) |
| Graphics: Metal, OpenCL, WebGL, WebGPU; 120 Hz. Also tessellation, draw commands encoded by the GPU, and ETC2 and ASTC textures, in our tests | Ray tracing in a real app: the only one tried, GravityMark, runs, but a picture takes more than a second in its ray tracing mode, and with the older, longer limit for a ray the graphics hung in some runs in its first picture and recovered (not seen in 24 runs with the present one) |
| Ray tracing: right in all our tests; off until you switch it on for an app | Every picture in time at 120 Hz: while scrolling 1.4 % of the refreshes are missed with one window behind, about 5 % with four. When very many pictures come unevenly it falls back to 60 pictures a second for some seconds |
| Touch with several fingers, touch keyboard, automatic turning | Sleep with a USB hub plugged in was not tried. The one hub tried runs at USB 3 speed only with its plug one way round; a stick does both ways |
| Wi-Fi, Bluetooth, speakers, microphones | A Bluetooth keyboard after a deep sleep: Bluetooth itself is back after 1 to 4 ms, typing was not tried |
| Front and rear camera in Photo Booth, one at a time; the rear one with automatic focus | FaceTime (not tried) |
| Deep sleep and wake; asleep it uses about 1.3 % of the battery an hour | A real cover (not tried; sleep and wake with a magnet work) |
| AirDrop with a Mac, both ways; 10 MB in 0.5 to 12 s | Apple services such as an Apple account (not tried) |
| Charge limit with macOS's own slider, also while it sleeps; running from the charger with the battery at rest (both off by default) | The charge limit when the charger is plugged in during a sleep: it can still charge past the limit until the tablet wakes |
| USB 3 sticks, hardware video, brightness; a USB 3 hub with a keyboard, a touchpad and drives | An external screen (HDMI or DisplayPort over USB-C): no picture yet. [What is known](docs/llm/state.md#an-external-screen-over-usb-c) |
| Sleep and wake with a magnet at the place of the cover's (off by default) | |
| Optional: a PIN lock screen; one panel for the tablet's own switches | |

Details, numbers and known faults: [docs/WHAT-WORKS.md](docs/WHAT-WORKS.md).

## Is this your tablet?

Only the **TB321FU** with a Snapdragon 8 Gen 3 (SM8650). It was built on the 12 GB / 256 GB model with Android 15 (ZUI 17.0.12.136). Other sizes need
other partition numbers. On any other tablet, similar name or not, **do not run anything from here that writes**.

## What can go wrong

- **Unlocking the bootloader and changing the partitions erase everything on the tablet.** Make a backup first.
- Writing to the wrong partition can damage the tablet for good. A few hold data made for your one tablet, and nobody can give them back to you.
- Never lock the bootloader again while anything but the original software is installed.
- Trying macOS from memory is much safer: the early stages write nothing, and a restart ends them.

## How to start

1. Read [docs/INSTALL.md](docs/INSTALL.md) once from start to end, before you touch the tablet.
2. Back up the tablet and check the backup.
3. Build the firmware and the kernel on an Apple silicon Mac.
4. Start the first stages from memory. They write nothing.
5. Only when those work: make room for macOS, copy it, and start it.
6. Last, and only if you want it: the start menu, so that no computer is needed.

Going back to Android alone is described in [the same guide](docs/INSTALL.md#going-back).

## Where to look

| You want to | Read |
|---|---|
| Install it | [docs/INSTALL.md](docs/INSTALL.md); step by step for an AI assistant: [docs/llm/from-zero.md](docs/llm/from-zero.md) |
| Fix a problem | [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md) |
| Look up a word | [docs/GLOSSARY.md](docs/GLOSSARY.md) |
| Know what works, and why something did not | [docs/WHAT-WORKS.md](docs/WHAT-WORKS.md) |
| Know how fast it is | [docs/SPEED.md](docs/SPEED.md) |
| Know how the deep sleep works, or bring it to another tablet | [docs/llm/sleep.md](docs/llm/sleep.md) (written for AI assistants) |
| Use the ray tracing hardware of an Adreno 750 in a driver | [docs/llm/ray-hardware.md](docs/llm/ray-hardware.md) |
| Understand the partitions | [docs/STORAGE.md](docs/STORAGE.md) |
| Know where the code comes from | [docs/SOURCES.md](docs/SOURCES.md) |
| Read every detail of the port, stage by stage | [docs/PORT-REFERENCE.md](docs/PORT-REFERENCE.md) (long) |
| Let an AI assistant do it | [Before you start](#before-you-start); it reads [AGENTS.md](AGENTS.md) |

If something is unclear, open an issue in this repository. Say which stage you are at and add the last lines of the console log.
Remove your serial number and your chip id first.

## Licence and thanks

GPL-2.0-or-later, see [LICENSE](LICENSE); files from other projects keep their own, listed in
[docs/PORT-REFERENCE.md](docs/PORT-REFERENCE.md#license). The Wi-Fi driver, UniXNU's own,
names no licence yet and is not covered by ours: [docs/SOURCES.md](docs/SOURCES.md). It continues [wzfh001/unixnu-y700-gen3](https://github.com/wzfh001/unixnu-y700-gen3), stands on
[UniXNU](https://github.com/UniXNU/UniXNU), and uses work from several sibling ports: [docs/SOURCES.md](docs/SOURCES.md).

Not made or approved by Apple or Lenovo.
