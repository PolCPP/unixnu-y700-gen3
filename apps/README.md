# apps

- `touchpad-helper`: some Bluetooth keyboards (here an "A1916", 21ce:b907) have a touchpad made only for Windows, which macOS shows no
  pointer for. This turns its reports into pointer, tap, scroll and swipes. Needs the Input Monitoring and Accessibility permissions, which macOS
  asks for again after each rebuild.
- `turn-screen`: turns the picture when the tablet is turned, from `kern.tb321fu_motion`.
- `touch-keyboard`: a keyboard on the screen, from the OPPO Pad Mini project. Needs the Accessibility permission again after each new build.
- `webcam`: drives the front camera and plays a USB webcam, so that macOS finds it by itself. Test version only. It needs the kernel's
  `package/camera`, its code hash in the trust cache, and a text file with the sensor's settings: `[front]`, then lines of "register value pause", the
  first two hexadecimal, the pause in microseconds. **That file is Lenovo's and not included.** `test/turns.c` checks the picture code on a Mac.
