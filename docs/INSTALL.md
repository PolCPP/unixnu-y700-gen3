# Installing macOS on the tablet

Read all of it before you begin. This is a map of the way, not a script that does it for you: at several points you must compare numbers with your own
tablet. The easiest way is to let an AI assistant do it with you: [the README](../README.md#before-you-start) has a text to give it. The exact commands are in [PORT-REFERENCE.md](PORT-REFERENCE.md); this page says what they are for and in which order.
The same way in small steps, each with what you should see and when to stop: [llm/from-zero.md](llm/from-zero.md), written for AI assistants.

## What you need

- A **rooted TB321FU**: bootloader unlocked, and root access to read its files. How to do that is not covered here. Unlocking erases the tablet.
- An **Apple silicon Mac** with Xcode. The build in `.github/workflows/package.yml` uses Xcode 26.6.
- LLVM 22 (`clang`, `lld`, `llvm-objcopy`, `llvm-nm`), Python 3, and Android's `adb` and `fastboot`.
- A recovery system that runs `adb` as root. TWRP was used here.
- A USB cable that carries data.
- macOS 27.3, build **26C5035r**, from Apple. No other build fits: the scripts check names and addresses of this one.
- Time and patience.

## What is erased, and when

| Step | Writes to the tablet | What you lose |
|---|---|---|
| Unlocking the bootloader | yes | everything in Android |
| Stages 1 to 4b, from memory | no | nothing |
| Making room for macOS | yes, the partition table | everything in Android |
| Copying macOS | yes, only the partition `unixnu` | nothing more |
| Stages from `6b` on | yes, macOS's own partitions | nothing of Android |
| The start menu | yes, `boot_a` | nothing, if you kept the original |

## 1. Back up first

Save every partition except `userdata`, and keep a second copy somewhere else. Four matter most:

- `boot_a`, the way back to a normal start,
- the partition table (first 6 and last 5 blocks of `sda`),
- `persist`, `modemst1`, `modemst2` and `fsg`, which hold data made for your one tablet,
- `devinfo` and `frp`.

Check the copies: compare their checksums with the tablet's. **You never write the last two groups.** They are saved, and otherwise left alone.

With backups on hand, [identify the RAM and disk layout offline](VARIANT.md). This only reads saved files; it is not an installer. A recognized layout never grants permission to repartition. Keep an existing installation intact.

## 2. Get the sources

Put these next to each other, at the commits named in [`upstream.toml`](../upstream.toml):

- this repository,
- [UniXNU](https://github.com/UniXNU/UniXNU), with its submodules,
- [uefi-sheng](https://github.com/UniXNU/uefi-sheng), the firmware sources.

Two of the commits need a trick: the one of `uefi-sheng` is no branch's tip, and the SoC sources in `feeds.toml` are gone from their first address.
[llm/from-zero.md](llm/from-zero.md#1-sources-and-tools) has the commands.

Some patches are not applied by the build. `patches/submodules`, `patches/adreno740` and `patches/unixnu` go into the UniXNU checkout by hand;
[llm/patches.md](llm/patches.md) says which goes where. Miss one, and the build either stops or gives you a kernel that fails later.

## 3. Take the files from your own tablet

[`proprietary-files.txt`](../proprietary-files.txt) lists them, [EXTRACT-STOCK.md](EXTRACT-STOCK.md) (in Chinese) and `scripts/extract-stock.sh` show
how. They go into `.cache/firmware`, which git ignores. They are Lenovo's and Qualcomm's: do not share them.

Also make a random 64-bit number once, the "unique chip id", and keep it outside every repository. macOS's keychain key comes from it.

## 4. Build

1. The firmware and its boot image: `scripts/build-tb321fu-firmware.py`, then `scripts/build-tb321fu-bootimg.py`.
2. The kernel: `./unixnu build kernel -D <this repository> --os macos-27.3-26C5035r`, run in the UniXNU checkout.
3. The rest: the empty data volume, the trust cache, the graphics driver, the system image. `.github/workflows/package.yml` and `userdata.yml` do
   all of this and are the best description of it.
4. One start image from all of it. `lab/stage.sh` builds and checks one.

Every step has a check script. **When a check fails, stop.** Do not go around it.

## 5. Try it from memory

`fastboot boot IMAGE` loads an image into memory and starts it. Nothing is written, and the tablet returns to fastboot by itself when its timer runs out.

| Stage | Shows that |
|---|---|
| `1` | the firmware starts and draws its menu |
| `2`, `3` | the kernel is loaded and begins |
| `4` | the kernel's messages arrive on your Mac over USB |
| `4-smp` | all eight cores run |
| `4b` | the same from slot a |

Go on only when stage `4b` works each time. `lab/run.sh STAGE` sends an image, and refuses when the tablet is not a `kirby` or the image has changed.

## 6. Make room for macOS

[STORAGE.md](STORAGE.md) explains the layout used here. **Its numbers fit one tablet.** Compute your own from your own partition table.

`lab/repartition.py` writes a prepared table from TWRP. It holds the checksums of the tables of one tablet, so on yours it stops at once. That is
on purpose. Change it only once you understand each of its checks.

## 7. Copy macOS and start it

1. Copy the system image to the partition named `unixnu`, and read it back to compare. `lab/write-root.sh` does this, again with one tablet's numbers.
2. Start the reading stages first: `5a`, `5c`, `6a`, `6b`. They tell you whether the kernel finds the right place.
3. The stages whose names end in `-first` make an empty data volume. **They erase macOS's own data, so use each only once.**
4. Go on step by step up to `7p`, the full desktop. All stages: [PORT-REFERENCE.md](PORT-REFERENCE.md#stages).
5. For every day, take the arguments `A7dpu` from `lab/args.sh`, with `RATE=120` for the panel's 120 Hz. `tb-sleep=1` in them is the deep sleep, `tb-curve=2` lets the graphics run slower at rest. Leave both out until everything else works.

Setup Assistant shows no window on this tablet. The account is made by a small job instead, see `package/account/account.sh`.

## 8. The start menu (if you want one)

The menu holds macOS and the tablet's own Android kernel in one image for `boot_a`.

1. `lab/dual.sh` packs it.
2. Start **both** systems through it from memory.
3. `lab/install-menu.sh check`, then `lab/install-menu.sh install`. It refuses to write an image you have not tried.
4. Start Android once. Then the tablet knows that the slot is good.

## Going back

- **Remove the menu:** `lab/install-menu.sh undo`, or flash your saved `boot_a` with fastboot. Android then starts as before.
- **Get the space back:** restore your saved partition table from TWRP. This erases Android's data and macOS.
- **Back to the original software completely:** use Lenovo's own package for the TB321FU. Only after that may you think about locking the bootloader.

If the tablet does not start, see [TROUBLESHOOTING.md](TROUBLESHOOTING.md).
