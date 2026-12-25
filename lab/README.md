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
- **Storage:** see `docs/STORAGE.md`. `write-root.sh` and `repartition.py` write to the tablet.
- `aoa.c` acts as a USB keyboard and touch screen for an Android without debugging.

Submodule patches are applied by hand in the UniXNU checkout: `patches/submodules/*.patch` hold all changes to `ArmCpu`, `GopFramebuffer`
and `AppleKeyStoreState` in one file each, `patches/adreno740/*` the one to `Adreno740`, `patches/unixnu/*` those to UniXNU itself.
