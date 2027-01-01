# AGENTS.md

Instructions for AI assistants working in this repository. People: start with [README.md](README.md).

**What this is:** the device part of a port of macOS 27.3 (26C5035r) to the Lenovo Legion Tab Y700 Gen 3 (TB321FU, "kirby", SM8650, Adreno 750). It holds
drivers, kernel patches, firmware overlay, build and check scripts. It is not a complete build tree: it is used by a checkout of
[UniXNU](https://github.com/UniXNU/UniXNU) at the commit in `upstream.toml`.

## Rules that come before everything else

1. **Never write to a tablet without the owner's yes to that exact step.** `fastboot boot` writes nothing by itself, but stages from `6b` on write to macOS's own partition.
2. **Never write** `persist`, `fsg`, `modemst1`, `modemst2`, `devinfo`, `frp` or `misc`. Never lock the bootloader again. Never touch slot b.
3. **Never commit or share** boot images, Apple's files, firmware, the chip id, serial numbers, partition dumps, sensor or camera settings lists, account files.
4. **Block numbers, checksums and sizes in `lab/` belong to one tablet.** Read them from the tablet in front of you before you use any.
5. **When a check script fails, stop and find out why.** Do not weaken the check.
6. **Say what you tested and what you only built.** These documents keep the two apart, and so should you.

The full list, with what needs a yes: [docs/llm/safety.md](docs/llm/safety.md).

## Read next, by task

| Task | File |
|---|---|
| Understand how it fits together | [docs/llm/architecture.md](docs/llm/architecture.md) |
| Find a file | [docs/llm/repo-map.md](docs/llm/repo-map.md) |
| **Rebuild the known-good state from nothing, step by step** | [docs/llm/from-zero.md](docs/llm/from-zero.md) |
| Make the add-on from your own files; get the webcam's settings; other firmware than ours | [docs/llm/addon.md](docs/llm/addon.md) |
| Build, check, start, test | [docs/llm/build-and-test.md](docs/llm/build-and-test.md) |
| Boot arguments, sysctls, cable switches | [docs/llm/switches.md](docs/llm/switches.md) |
| What each patch does and where it goes | [docs/llm/patches.md](docs/llm/patches.md) |
| Addresses, chips, partitions | [docs/llm/hardware.md](docs/llm/hardware.md) |
| Mistakes already made once | [docs/llm/lessons.md](docs/llm/lessons.md) |
| **Deep sleep: how it works, how to bring it to another tablet** | [docs/llm/sleep.md](docs/llm/sleep.md) |
| The Adreno 750's own ray instruction, for driver writers | [docs/llm/ray-hardware.md](docs/llm/ray-hardware.md) |
| A fault, step by step | [docs/llm/debugging.md](docs/llm/debugging.md) |
| What works, what is open | [docs/llm/state.md](docs/llm/state.md) |

Read `safety.md` and `lessons.md` before you change a driver or start an image.

## Working here

- `docs/PORT-REFERENCE.md` is about 940 lines. Search it; do not load it whole.
- `docs/PORT-REFERENCE.md` and `STATUS.md` describe the port up to stage 7p, mid December 2026. Where they differ from `docs/WHAT-WORKS.md` or `docs/llm/`, the newer ones are right.
- `drivers/Ath12kWifi/AGENTS.md` has its own rules for that folder.
- Keep the SPDX line of each file. A new file names its licence and its source.
- Match the style around you: long lines, short comments that give the reason, a source for each register value.
- A kernel patch goes into `patches/xnu-12377/series`. A new package source must also be named in the build script that compiles it (`scripts/build-tb321fu-*.py`).
- The check scripts look for certain strings and symbols in the kernel. If you change a log line, search `scripts/check-*.py` for it.
- After a change of behaviour, update `docs/WHAT-WORKS.md` and `docs/llm/state.md`, with the date.
- What you cannot do from a computer: see the screen, hear sound, press buttons, plug cables. Ask, and say exactly what you need.
