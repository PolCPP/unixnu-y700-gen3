# apps

- `touchpad-helper`: some Bluetooth keyboards (here an "A1916", 21ce:b907) have a touchpad made only for Windows, which macOS shows no
  pointer for. This turns its reports into pointer, tap, scroll and swipes. Needs the Input Monitoring and Accessibility permissions, which macOS
  asks for again after each rebuild.
- `pin-lock`: a PIN instead of the password, on the lock screen and after a start. From the OPPO Pad Mini project: `original/` is theirs, `adapt.py` makes it English and
  fits it to this screen, `app/` is a small window to set the PIN and to lock before a sleep. `build.sh` makes a kit, `install.sh` puts it on the tablet as root, `rescue.sh` brings the
  normal login back. **It changes how one logs in:** keep a remote shell open while you try it. A file named `trial` turns automatic login back on after ten minutes without a
  login; delete it once all is well. Its helper also holds back `audiomxd`, which otherwise uses a whole core at the login window.
- `turn-screen`: turns the picture when the tablet is turned, from `kern.tb321fu_motion`, with an icon in the menu bar to lock it (`defaults write local.turnscreen MenuBar -bool true`, then restart its agent). Its Control Center button does not start on this tablet: open problem in `docs/llm/state.md`.
- `touch-keyboard`: a keyboard on the screen, from the OPPO Pad Mini project. Needs the Accessibility permission again after each new build.
- `webcam`: drives the front camera and plays a USB webcam, so that macOS finds it by itself. With a `[rear]` part in the settings it starts itself once more (`--rear`) as a second webcam, "Rear Camera";
  a lock file lets only one camera run at a time. It needs the kernel's
  `package/camera`, its code hash in the trust cache, and a text file with the sensors' settings: `[front]` or `[rear]`, then lines of "register value pause", the
  first two hexadecimal, the pause in microseconds. **That file is Lenovo's and not included.** `test/run.sh` checks the program on a Mac.
  The rear camera's longest exposure is kept short here, because its number stands in that file: see `REAR_LINES` in `camera.c`.
