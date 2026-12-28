# lab

The scripts this port was built and tested with, as they are: for one Mac and one tablet, working in `~/unixnu-tb321fu`. Set
`TB321FU_SERIAL` (from `fastboot devices`), `TABLET` (the address macOS got from Wi-Fi), `ACCOUNT_FILES` (a folder with the files `name`
and `password`, for Screen Sharing) and `PICTURES`.

- **Build:** `kernel.sh` (kernel and its check), `build-metal.sh` and `pack-metal.sh` (graphics driver), `stage.sh` (one image, checked),
  `dual.sh` (the same with the start menu). `args.sh` holds the kernel arguments; `A7dpu` is the everyday set.
- **Start:** `run.sh STAGE` loads an image into memory with `fastboot boot`; `start-macos.sh` does that and keeps it running;
  `redo.sh` and `retest.sh` restart into the newest image, `testup.sh` then switches the drivers on. None of them writes to the tablet.
- **Use from the Mac:** `remote.py` types, clicks, swipes and presses buttons over USB, in upright panel coordinates; `ck.sh` and
  `dg.sh` take places in the sideways picture; `see.sh` takes a picture; `tab.sh` runs a command in Terminal.
- **Measure:** `fps.py`, `frames.py`, `compare.sh`, `cpu.py`, `sleeptest.sh`.
- **Sleep:** `more.zsh` (test sleeps of the everyday version, checked by its log), `broken.zsh` (power button pressed again while it falls asleep), `deeptest.sh`, `supplytest.sh`, `gputest.sh` and
  `screentest.sh` (one part each), `alarmtest.sh`, `busfind.sh`, `keepfind.sh` and `entryorexit.sh` (search for what freezes it), `nap-image.sh` (an image for one test before macOS
  starts), `again.sh` (restart from memory). What to do with them: `docs/llm/sleep.md`. They restart the tablet when a sleep fails.
- **Storage:** see `docs/STORAGE.md`. `write-root.sh` and `repartition.py` write to the tablet.
- `aoa.c` acts as a USB keyboard and touch screen for an Android without debugging.

- **After a crash:** `crashlog.sh` reads the last messages from TWRP (its block number fits one tablet), `fbunstick.m` frees a fastboot that waits
  for the rest of a broken transfer; build it to `tools/fbunstick`.

The scripts lie side by side in `~/unixnu-tb321fu`, not in a folder `lab`. Some call `t.sh`, which is not here: write your own that runs one command on the
tablet, such as `ssh YOUR_TABLET "$@"`. Folder layout and traps: `docs/llm/build-and-test.md`.

Submodule patches are applied by hand in the UniXNU checkout; what goes where, and in which order: `docs/llm/patches.md`.
