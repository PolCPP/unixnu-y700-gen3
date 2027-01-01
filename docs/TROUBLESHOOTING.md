# Troubleshooting

## The tablet does not start

| You see | What it probably is | What to do |
|---|---|---|
| Black screen, the Mac sees a "QUSB_BULK" device | the chip's emergency mode (9008) | hold **Volume Down and Power for 10 to 20 seconds** |
| The fastboot screen | the safety timer ended a start; nothing is broken | start again, and read the console log |
| It starts in recovery instead | a note for the bootloader was left in `misc` | choose Reboot, then System |
| Android stays on its start animation | Lenovo's Android 15 hangs when the battery reads exactly 100 % | take the charger out until it shows 99 % or less, then start Android; see [below](#android-hangs-with-a-full-battery) |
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

**The desktop stands still for good after heavy graphics, but the tablet still answers over the cable.** In versions up to `33434709` one graphics job of more than about 1 to 1.5 s does that; only a restart helps. Newer ones throw the job away and go on;
the picture stands still for about a second. If the console says `the graphics are LOST`, the restart did not work: keep the log from `metal fault` on, then restart the tablet.

**Apps crash at the start with `EXC_ARM_DA_ALIGN`.** Memory was adopted with the wrong type. `tests/gpu/surfclear.m` shows it at once.

**Wi-Fi is very slow.** Close Finder's AirDrop window: AirDrop uses the same radio. `awdl=0` as a kernel argument switches AirDrop off.

**Wi-Fi does not come back at once after being switched off.** Wait 10 seconds. If the Wi-Fi chip itself has crashed, it takes up to about 40 seconds. In versions up to `9ecf03b7` such a crash needed a restart of the tablet: scans still worked, every join failed.

**AirDrop to a Mac takes 10 seconds to a minute for a small file.** Versions up to `9ecf03b7` (2026-12-30) do that; the current one needs 1 to 2 s for 10 MB.

**AirDrop to the tablet is slow or stops.** Versions before 2026-12-30 lost packets on AirDrop's fast link and held replies back.
Cancel and send again, or update. Waiting for the first minutes after a start, as this page advised before, was not the cure.

**A send to a MacBook stays at "Waiting...".** Open the MacBook's lid. With the lid closed the tablet still lists it, even if a tool keeps the Mac awake, but the question comes
minutes late or not at all. With the lid open it took about two seconds, without any AirDrop window. If it still waits: cancel, run `killall sharingd` on the tablet while no send is running, and send again.

**The tablet does not find the Mac.** Open Finder's AirDrop window on the Mac: it then announces itself afresh. The two must
have been connected once with the code the Mac shows. A question that arrives while this window is open is shown inside it, not as a notification.

**A send fails when nobody answers.** The Mac gives up a question after about 45 s. Send again and press "Accept" sooner.

**The Mac still does not show itself, or shows the tablet twice.** A send that was cut off, for example because the tablet restarted in the middle, leaves
AirDrop on the Mac stuck, and it also keeps the Mac awake. `pmset -g assertions | grep AirDrop` on the Mac shows such a leftover when no transfer is running.
`killall sharingd` on the Mac ends it; macOS starts it again by itself. Do not restart the tablet during a send.

**AirDrop broke after `sharingd` and `rapportd` were ended together on the tablet.** Restart the tablet. Ending `sharingd` alone is fine while no send runs and no
send window is open; the two at once leave AirDrop registered with the old `rapportd`, and nothing is received any more until a restart.

**The Mac does not find the tablet.** Set the tablet to "Everyone", and keep both awake. It needs the kernel arguments `bt_pcie_srs=2 bt-transport-override=3`.

**The Bluetooth keyboard's touchpad does nothing.** Some keyboards have a touchpad only Windows understands. `apps/touchpad-helper` translates it.

**The Bluetooth keyboard is silent for 13 to 20 seconds after a sleep.** Versions up to `0a8d2877` lost the settings of Bluetooth's serial port in every deep sleep, and macOS only started Bluetooth again after a wait of 10 s. Update.

**A program says "Caused GPU Timeout Error".** One of its graphics jobs took longer than about 1 to 1.5 s, hung, and was thrown away. The results of that command buffer are missing; the program can go on. Older versions said nothing. To look for the cause start it from Terminal with `NATIVE_METAL_WATCH=3`, see [switches.md](llm/switches.md#graphics-driver-environment).

**A USB hub, keyboard or mouse is not found.** That part was never tried with a real hub; please tell us what happens. `sysctl kern.tb321fu_usb_auto` must say 1, and the other cable must be out. For the second socket set it to 2 (`sudo sysctl kern.tb321fu_usb_auto=2`); that socket has USB 2 only.

**The helper or the touch keyboard stopped after an update.** macOS asks again for the permissions after each new build: System Settings, Privacy & Security.
Update the touch keyboard with its `update.sh`: it keeps the old one, and `update.sh back` changes the two again. `osascript -l JavaScript state.js`, on the tablet, asks the running keyboard how it is; `"trusted":true` means that it may type.

**The touch keyboard goes on deleting by itself, or Shift or Command seems stuck.** Builds from before 2027-01-01 did that when the keyboard was hidden, or the tablet locked, while a finger was on it. Update the keyboard.

**A program says that a graphics job failed (error -10), and the picture was fine.** Versions up to `45840513` report that by mistake. Update.

**A USB stick is not found.** Both sockets share one controller, so only one can carry data. Take out the cable to the Mac. For a stubborn one, `kern.tb321fu_usb=7`
uses USB 2 only and `6` takes the plug the other way round.

**There is no camera, or only the front one.** The rear one comes a few seconds after the front one is opened, or after a minute; it needs a `[rear]` part in the settings. The program needs the sensors' settings from your own tablet, in a text file that `lab/pack-metal.sh` packs with it. The file is not here, because the settings are Lenovo's.

**Something in an app comes minutes or hours late, or never.** Many of Apple's libraries take the clock to run at 24 MHz; this chip's runs at 19.2 MHz. Start with the kernel argument `tb-clock=1`.
`tests/clock/clockcheck.c` shows which clock programs see. (Copies from before 2027-01-02 also say FAILED when they only ran with a low priority.) A restart helps for a while, because the delay is a quarter of the time since the start.

**macOS closes programs, or says that the memory is full, although few are open.** Versions up to `b1792d56` keep the graphics memory of every program that has ended. Restart the tablet, and update ([what it was](WHAT-WORKS.md#memory-that-ended-programs-left-behind)).

**It does not sleep when the cover closes, or sleeps by itself.** `sysctl kern.tb321fu_cover` must say 3; after a restart it is 0 until Tablet Controls sets it at login. `kern.tb321fu_cover_state` says 1 while a magnet is near: move it along the edge until it does.
After 10 sleeps in a minute it pauses for 20 s. A magnet in a stand or on the back can put it to sleep: `sysctl kern.tb321fu_cover=0`. A real cover was not tried yet.

**An app says that there is no ray tracing.** Choose it with `raytracing on NAME`, then quit it and open it again. An app that asks for an Apple GPU family and not for `supportsRaytracing` does not get it.

**The battery is empty in the morning.** Check that the kernel arguments hold `tb-sleep=1`; without it only the processor stops asleep and about 10 % an hour goes. With it
the memory rests too and it was about 1.3 % an hour in the one measurement so far (4.5 hours, cable out), so about a tenth of the battery in a night.

**The tablet is warm and slow although nothing runs.** Versions from 2026-12-28 up to `505c2367` can keep one core busy for up to an hour after somebody nearby used AirDrop. Update. Until then restart, or switch AirDrop off with the kernel argument
`awdl=0`. In the newer ones look at the console line `TB710FU Wifi: heartbeat`: `passes=` stays below about 30,000.

**The battery display stands still, `pmset -g batt` never returns, or Screen Sharing times out after half an hour or more.** macOS's power service hangs. All versions up to `ee9c4e47` do that, mostly 30 to 90 minutes after a start. Restart the tablet, and update. In a newer version this must not happen;
if it does, run the test program `tests/ask.c` on the tablet and keep its answer.

**It takes 15 to 30 seconds to fall asleep.** Some program did not answer in time. `pmset -g log | grep -iE 'ack|is slow'` names it. If it names the "AirPort configd plug-in", update: versions up to
`9ecf03b7` kept a Wi-Fi scan waiting until the wake.

**The tablet freezes in a sleep, and a camera was used before.** Versions up to `9ecf03b7` leave a part of the camera on, and the next deep sleep does not come back; after about a minute the tablet restarts by itself.
Until you have a newer version, restart after using the camera. The kernel and the webcam program belong together: install both.

**It does not charge although the plug is in.** A charge limit or passthrough may be on: look at Charging in Tablet Controls (or the older plug icon in the menu bar) and at System Settings > Battery (macOS's own limit), or run `sysctl kern.tb321fu_charge`. `sudo sysctl kern.tb321fu_charge_limit=0 kern.tb321fu_charge_bypass=0`
lets it charge if macOS's own limit is at 100 % too; that takes 20 to 40 seconds. After reaching a limit, charging starts again only 5 % below it.

**The battery goes down although a limit or passthrough holds and the plug is in.** The port gives less than the tablet uses: a computer's port gives about 6 W, a game needs more. Use a stronger charger. Once the port gave only about 1.3 W for three
minutes after a pause, for no reason we know, and then recovered.

**It charged past the limit.** Was the plug put in while the tablet was asleep? Then it charges on until it wakes, unless the level was already near the limit. Otherwise a sleep is watched: `sysctl kern.tb321fu_charge_watch` must say 1 (versions up to `0a8d2877` do not have it and only watch while awake).
A pause that already holds stays.

**The screen stays black after a sleep.** Wait 10 seconds and press the power button once more. Up to `505c2367` a press could get lost while the tablet was falling asleep or half awake. If nothing happens, hold Volume Down and Power for 10 to 20 seconds; nothing
is broken. The [sleep guide](llm/sleep.md#8-when-it-does-not-come-back) has a table of causes.

**Wi-Fi is missing after a sleep.** Its module was off and starts anew: usually 4 to 16 seconds, once 28.

**A command says a program is damaged or is killed at once.** Its code hash is not in the trust cache, see [GLOSSARY.md](GLOSSARY.md).

## Finding out more

- **Console log:** the kernel's messages come over the USB cable. `lab/console.py FOLDER SECONDS` writes them to a file.
- **After a crash without a cable:** `sudo sysctl -n kern.tb321fu_prev_log` shows the last messages of the start before.
- **Everything extra off:** the kernel argument `tb321fu-plain=1` leaves all the faster settings off. If the fault goes away, one of them is the cause.
- **For a systematic search:** [llm/debugging.md](llm/debugging.md). It is written for AI assistants, but it is plain text for people too.

## Android hangs with a full battery

Seen on 2026-12-30 (ZUI 17.0.12.136) after a night on the cable, in 4 starts of 4. **Lenovo's own original `boot_a` does the same**, so neither macOS nor the start menu is the cause.

- What you see: the start animation never ends. In the log: `BatteryService: health: Waited 58008ms for callbacks`, and about once a minute Android's main process starts over.
- Why: with a battery level of 100 %, `BatteryService.updateUISocforHealthInfo` uses an object (`mZeroBatteryWarning`) that does not exist yet that early. The first battery report is lost in a
  `NullPointerException`, and Android waits for it for ever. Read in the log and in the tablet's own `services.jar`.
- What to do: do not let it go on repeating. Restart into macOS or switch it off, take the charger out until the battery shows 99 % or less, then start Android.
- A lower level is enough: on the same day Android started normally at 98 % and at 97 %. Only exactly 100 % hangs. A charge limit set in macOS keeps the battery away from it, as long as the tablet is awake.
- To tell it from a broken tablet: recovery shows the battery normally. The first lines matter, so record with `adb logcat -b all` as soon as `adb` answers; hang reports lie in `/data/anr`.
