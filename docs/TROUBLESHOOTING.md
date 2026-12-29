# Troubleshooting

## The tablet does not start

| You see | What it probably is | What to do |
|---|---|---|
| Black screen, the Mac sees a "QUSB_BULK" device | the chip's emergency mode (9008) | hold **Volume Down and Power for 10 to 20 seconds** |
| The fastboot screen | the safety timer ended a start; nothing is broken | start again, and read the console log |
| It starts in recovery instead | a note for the bootloader was left in `misc` | choose Reboot, then System |
| Android asks to be set up | its data was erased when the partitions changed | normal; switch USB debugging on again before you need `adb` |
| fastboot sees the tablet but does not answer | an earlier transfer broke off | `lab/fbunstick.m` sends the missing bytes, or restart the tablet |
| The start stops before any message | often the early memory setup, or a wrong device tree | put `-v` back into the kernel arguments; compare with stage `4` |
| Still nothing after a changed menu | the image in `boot_a` | flash your saved `boot_a` |

A tablet that sleeps does not answer over USB or Wi-Fi either. Press the power button before you look for a fault.

## macOS runs, but

**The Mac does not see the tablet over USB.** Unplug the cable and plug it in again. If that does not help, run this on the tablet, which restarts the port:

```
sudo sysctl kern.tb321fu_usb=2; sleep 3; sudo sysctl kern.tb321fu_usb=0
```

Versions before 2026-12-29 left the port off after a start from the tablet's own storage; now it wakes by itself within seconds. To see what the port says:
`sudo sysctl kern.tb321fu_usb=1; sudo dmesg | grep 'fu usb'`, right away, because the messages of a busy system push it out within minutes.

**It goes off after a while.** A timer restarts the tablet when nobody extends it, so that a hung system comes back. A job on the tablet
(`org.unixnu.tb321fu.awake`) extends it every 10 minutes. Check that the job runs: `sudo launchctl print system/org.unixnu.tb321fu.awake`.

**The whole tablet freezes under heavy graphics.** The cause is known and cured in the current code, see "The GPU stopped the whole tablet" in
[WHAT-WORKS.md](WHAT-WORKS.md). Older builds with a higher graphics speed or the shared cache still have it.

**Apps crash at the start with `EXC_ARM_DA_ALIGN`.** Memory was adopted with the wrong type. `tests/gpu/surfclear.m` shows it at once.

**Wi-Fi is very slow.** Close Finder's AirDrop window: AirDrop uses the same radio. `awdl=0` as a kernel argument switches AirDrop off.

**Wi-Fi does not come back at once after being switched off.** Wait 10 seconds.

**AirDrop is very slow or fails.** Wait until the tablet has been up for about five minutes and send again: right after a start the fast link often does not work.

**AirDrop finds nobody.** Set "Everyone" on both devices, and keep both awake. It needs the kernel arguments `bt_pcie_srs=2 bt-transport-override=3`.

**The Bluetooth keyboard's touchpad does nothing.** Some keyboards have a touchpad only Windows understands. `apps/touchpad-helper` translates it.

**The helper or the touch keyboard stopped after an update.** macOS asks again for the permissions after each new build: System Settings, Privacy & Security.

**A USB stick is not found.** Both sockets share one controller, so only one can carry data. Take out the cable to the Mac. For a stubborn one, `kern.tb321fu_usb=7`
uses USB 2 only and `6` takes the plug the other way round.

**There is no camera.** The program needs the sensor's settings from your own tablet, in a text file that `lab/pack-metal.sh` packs with it. The file is not here, because the settings are Lenovo's.

**The battery is empty in the morning.** Check that the kernel arguments hold `tb-sleep=1`; without it only the processor stops asleep and about 10 % an hour goes. With it
the memory rests too and it was about 1.3 % an hour in the one measurement so far (4.5 hours, cable out), so about a tenth of the battery in a night.

**It takes half a minute to fall asleep.** Some program did not answer in time. `pmset -g log | grep -i ack` names it.

**The screen stays black after a sleep.** Wait 10 seconds and press the power button once more. If nothing happens, hold Volume Down and Power for 10 to 20 seconds; nothing
is broken. The [sleep guide](llm/sleep.md#8-when-it-does-not-come-back) has a table of causes.

**Wi-Fi is missing after a sleep.** Its module was off and starts anew: usually 4 to 16 seconds, once 28.

**A command says a program is damaged or is killed at once.** Its code hash is not in the trust cache, see [GLOSSARY.md](GLOSSARY.md).

## Finding out more

- **Console log:** the kernel's messages come over the USB cable. `lab/console.py FOLDER SECONDS` writes them to a file.
- **After a crash without a cable:** `sudo sysctl -n kern.tb321fu_prev_log` shows the last messages of the start before.
- **Everything extra off:** the kernel argument `tb321fu-plain=1` leaves all the faster settings off. If the fault goes away, one of them is the cause.
- **For a systematic search:** [llm/debugging.md](llm/debugging.md). It is written for AI assistants, but it is plain text for people too.
