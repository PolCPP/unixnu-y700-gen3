# Touchpad (add-on, off by default)

For some unofficial Bluetooth keyboards whose touchpad macOS does not recognise. Made for and tried with one: "A1916" by Hailuck, vendor 0x21ce, product 0xb907. Its touchpad
speaks only the language of Windows touchpads, so macOS shows no pointer for it. This program turns its reports into pointer, tap, scroll and swipes.

**Install it only if you have such a keyboard.** It asks macOS for that vendor and that product, both exactly, and opens nothing else: other keyboards, and Apple's, are never opened. Of that one keyboard
it uses only the touchpad's reports (number 6); key presses are thrown away unread. It needs the permissions Input Monitoring and Accessibility; Tablet Controls itself needs neither.

Pack it with `./build.sh`, then run `./install.sh` from the package on the tablet. With Tablet Controls there it becomes an add-on with a tile; without, it runs by itself. `./install.sh remove` takes it away.

The program is `apps/touchpad-helper`, unchanged. Another keyboard of this kind needs its numbers and the shape of its reports in the program (`main.m`, `decodeA1916` in `engine.h`).
