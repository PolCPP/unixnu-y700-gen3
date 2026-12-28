# Debugging

## 1. What do you have?

| Source | How | Needs |
|---|---|---|
| Console over USB | `lab/run.sh` writes `ws/out/run-*/console.log`; alone: `lab/console.py FOLDER SECONDS` | cable, `usb-console=1` |
| The start before | `sysctl -n kern.tb321fu_prev_log` as root | macOS running again |
| The same from TWRP | `lab/crashlog.sh` (block number of one tablet; compare first) | recovery |
| macOS's own log | on the tablet `log show ... > /dev/console` | Terminal |
| The screen | `lab/see.sh` over Screen Sharing | network, an account |
| Bars at the top of the screen | colours in [PORT-REFERENCE.md](../PORT-REFERENCE.md#firmware) | eyes: ask the user |

Most lines of this port begin with `tb321fu`; buttons and Bluetooth use `[TB321FU-BTN]` and `[TB321FU-BT]`. `lab/marks.py` shows when each part of a start was reached.

## 2. How far did it get?

| Last sign of life | Look at |
|---|---|
| fastboot refuses or ignores the image | image size, `bootimg` settings, `lab/fbunstick.m` |
| coloured bars only | shim or UEFI: `firmware/BootShim`, `scripts/check-tb321fu-fv.py` |
| `DARWINBOOT: boot refused` | the payload; the line below names the check |
| blue and magenta bars, no console | early kernel: memory map, page tables, `dts` |
| console ends early | that driver; compare with stage `4` |
| `Waiting on` root | storage: stages `5a` to `6a` |
| `persistent store state N` panic | the Data store: [PORT-REFERENCE.md](../PORT-REFERENCE.md), search `store state` |
| launchd ends | `initproc-trace=1 crash-trace=1` |
| cursor, no desktop | graphics: `tb321fu gpu: level` lines |
| desktop, then a stop without a message | a register access or the memory network: section 4 |
| ends after a fixed time | the safety timer: `kern.tb321fu_stay`, job `org.unixnu.tb321fu.awake` |

## 3. Is it one of the extras?

1. Start with `tb321fu-plain=1`. Fault gone: one of the settings in `Tb321fuExtras.c`.
2. Turn them on one by one with `remote.py set`, and wait after each.
3. Still there: leave out devices, `wifi=0`, `tb321fu-bluetooth=0`, `audio=0`, `buttons=0`.
4. Start the last image known to be good. If that fails too, it is not your change.

## 4. The tablet stops without a word

1. Write a line before each step, to the console and unbuffered. The last line names the step. `tests/power/live.sh` works like that.
2. Make the step repeatable and small. The freeze became "read an area larger than the graphics chip's own cache".
3. Change one setting per start. `tests/power/isolate.sh` goes through the cache settings.
4. Compare the registers with Linux's driver for the SM8650 and with the state Android leaves.
5. When it is cured, put the old value back once and see it fail.

Each try is a hard restart. Ask the owner first, and run `sync` before.

## 5. By part

| Part | First questions |
|---|---|
| Graphics, wrong picture | cache off? Same on a Mac? Smallest shader: `tests/gpu/translator/ir.sh` |
| Graphics, slow | `lab/fps.py`; is it the processor (`lab/cpu.py`) or the graphics? |
| Uneven pictures | `remote.py set frames 1`, then `lab/frames.py`: time per core |
| Wi-Fi | `log-wifi=1`; signal and access point; is AirDrop open? |
| Bluetooth | lines with `[TB321FU-BT]`; is `bluetoothd` retrying? |
| AirDrop | both on "Everyone"? Then Bluetooth advertising, then the Wi-Fi slots |
| Sound | does the DSP run (`adsp`)? Is the plug-in's hash trusted? |
| USB | `remote.py set usb 1` prints power, clocks, PHY and both sockets without writing |
| Video | `sysctl hw.tb321fu_video`; `tests/video` picture by picture |
| Sleep | was it asleep or dead? Uptime; `lab/more.zsh 12 12`; table of symptoms in [sleep.md](sleep.md#8-when-it-does-not-come-back) |
| Memory | `tests/gpu/surfclear.m` first |

## 6. Before you say it is fixed

- Did the same test fail before the change, and does it pass now, more than once?
- Also after a restart, and after sleep and wake?
- Is it in the image you tested? `shasum` of the kernel, and the time of the build.
- Write down what you did **not** try.
