# Lessons

Each of these cost hours once. Symptom first, then cause.

## Registers and hardware

- **A driver faults or resets on a harmless-looking register access.** The hypervisor emulates the interrupt controller and the SMMU. Use one plain `ldr` or `str` per access, no writeback, no pairs, no `memcpy`.
- **Reading a wrong pin address resets the tablet at once.** The pins begin `0x100000` after the address in the device tree.
- **Memory shared with the DSP panics in `memset`.** It is device memory: only aligned single accesses.
- **A PLL set up a second time stalls the tablet.** Check first whether it runs. True for the camera's PLL0.
- **Camera writer waits for ever.** Its memory network needs a handshake (`0xac1305c`, answer at `0xac13060`) while the ICP, ICP-AHB and NRT clocks run. The writer needs its address again for each picture.
- **Bulk reads of unknown ranges stall.** Read one register at a time, and print its name first, so the last line names the culprit.
- **Host mode finds no USB device.** The repeater between PHY and socket learns its role only when both start: reset it with the PHY. With a USB 3 drive already plugged in, start USB 3 first.
- **The whole tablet stops under graphics load, no message.** Queue order at the memory network, see `package/power/Tb321fuSystemCache.cpp`. Compare such settings with Linux's drivers for the same chip before you suspect voltages.

## Sleep

The full story is in [sleep.md](sleep.md). The ones that hold elsewhere too:

- **The tablet never comes back from a deep sleep, no message.** It may hang before your first instruction, in requests the hardware sends by itself. Find out first whether it hangs going in or coming out.
- **A leftover of the bootloader** (the debug trace clock, half on) made a network of the chip refuse to restart. Linux cures it by accident. When Linux can and you cannot, on the same tablet, halve Linux's drivers.
- **"Idle" is not "off".** A PCIe link without traffic and a graphics controller without work both kept the memory from coming back.
- **A sleep that "woke" is not a good sleep.** Test each device, and the second and third sleep.
- **An old fault in a status register looks like a new one.** Clear it before you test.
- **Falling asleep takes exactly about 28 or 30 seconds.** That is a time limit: some program or driver did not answer. `pmset -g log` names it.

## Kernel

- **`isb; mrs ...` does only the `isb`.** Apple's arm64 assembler takes `;` for a comment. Use `\n\t`. `scripts/check-tb321fu-asm.py` finds it.
- **Strange panics after adding a kernel option.** Drivers were built with the old structure layout. Build twice.
- **No output at all with more than 6 GB.** Too few early page tables (`tb321fu-4k-bootstrap.patch`).
- **Apps die with `EXC_ARM_DA_ALIGN`.** Adopted memory must count as DRAM in `is_dram_addr`. Ordinary memory tests do not show it, `tests/gpu/surfclear.m` does.
- **Kernel functions called with only some interrupts masked** break in odd ways. Use `ml_set_interrupts_enabled`.
- **A restart ends in emergency mode (9008).** The display's address translation was still on. The reset hook gives it back first; a real hang can still end there.
- **macOS stops programs although swap is free.** Limits of an iPad. See `tb321fu-mac-compressor.patch`.
- **Logins loop, `usermanagerd` dies.** `persistent_data = true` is missing in `board.toml`.

## macOS

- **Setup Assistant shows nothing.** It never draws here; `package/account/account.sh` makes the account.
- **A program is killed at once.** Its code hash is not in the trust cache. Each rebuild has a new hash. This also holds for the sound plug-in and the webcam program.
- **A rebuilt app has lost its permissions.** Ad hoc signatures change with each build; the user must allow it again.
- **The desktop turns grey after 15 s, the wallpaper crashes.** The Data volume has no APFS role. `diskutil apfs changeVolumeRole <volume> D`.
- **Programs with system extensions refuse to run "outside Applications".** Data volume mark, see `patches/xnu-12377`.
- **A USB device made by a program is found but stays off.** It asked for 500 mA; the port gives 496. Also: a setup packet is answered with length 0, and `AppleUSBUserHCI` must be among the kernel's drivers.
- **A webcam or other program dies with an illegal instruction.** The cores have SVE, macOS does not switch it on. Build with `+nosve+nosve2`.
- **`audiomxd` and `configd` use a whole core at the login window.** A fault of macOS: `audiomxd` asks again without a pause when `audioaccessoryd` is not running. The PIN lock's helper holds it back until somebody logs in (`apps/pin-lock`, from the OPPO project): 64 % became about 4 %.
- **Dragging a window is uneven at 120 Hz.** Pictures came late when the compositor's thread changed cores. Bound to the fastest core (`tb321fu-prime=3`): 0 to 3 late of 119, before 37 to 98.
- **AirDrop's window opens but finds nobody.** That was three separate faults: Bluetooth advertising held back, Wi-Fi visits shorter than a channel switch, and then wrong social channels. A window that opens proves nothing; send a file and compare checksums.

## Graphics

- **A driver fix changes nothing.** The shader cache on disk. Test with `NATIVE_METAL_DISABLE_DISK_CACHE=1`.
- **Two graphics chips disagree.** Run the kernel on the processor and let that decide (`tests/gpu/fuzz/cpu.py`).
- **Writes beyond 256 MB land at the start of a buffer.** Descriptor limit, `tests/gpu/bigbuf.m`.
- **Streaks of an older picture.** Missing cache cleaning, in either direction: `surftest`, `surfback`.
- **Screen sharing breaks after a driver change.** It uses OpenCL. Keep the cable open as a second way in.

## Working with the tablet

- **It "crashed", but it was asleep.** Look at the uptime first.
- `remote.py stay N` replaces the time left. `stay 5` restarts five minutes later.
- **Typed text went into the Finder** and began renaming a file. `tab.sh` types only when Terminal answers.
- **Places on the screen:** `remote.py click` counts on the upright panel. For a spot (x, y) of the sideways picture use (y, 1-x).
- **Never mix scripted touches with a real finger.** macOS saw 240 touches a second and hung.
- **TWRP drops USB once, about 12 s after its start.** Wait, or a transfer breaks.
- **fastboot hears nothing after a broken transfer.** `lab/fbunstick.m`.
- **Listing `~/Downloads` on the tablet hangs.** macOS asks for permission on its screen.
- **The first screen picture after a start is black.** Ask again.
- **zsh:** quote patterns; an unmatched one is an error.

## Method

- Look into sibling ports and newer upstream versions first. Wi-Fi, key store, sound and AirDrop were solved there.
- Change one thing, and keep the last good image and its hash.
- Prove a cause in both directions: put the fault back and see it return. That settled the freeze.
- A number from a specification is not a measurement. By eye the screen reaches around 500 nits, not what the calculation from the LED current said.
