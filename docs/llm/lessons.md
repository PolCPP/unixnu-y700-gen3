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
- **Falling asleep takes exactly about 28 or 30 seconds.** That is a time limit: some program or driver did not answer. `pmset -g log` names it. Once it was 15.8 s, and the name was "AirPort configd plug-in": see [sleep.md](sleep.md#11-open).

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
- **`sharingd`, `BlueTool`, Control Center or AirPlay stand still for 5 s.** `libMobileGestalt` waits that long for a service named `AppleDiagnosticDataAccessReadOnly`. An empty one is enough (`package/power/Tb321fuBattery.cpp`); the lookup then fails at once.
- **Dragging a window is uneven at 120 Hz.** Pictures came late when the compositor's thread changed cores. Bound to the fastest core (`tb321fu-prime=3`): 0 to 3 late of 119, before 37 to 98.
- **Helpers of Safari are refused every 10 s, "Launch Constraint Violation (enforcing)".** Launch constraints look at where a program lies. We had kept the App cryptex at its hidden mount point (`patches/ufs/0009`), and `launchd` takes only what is on the system volume itself for a system service. Cure: `patches/xnu-12377/tb321fu-app-cryptex-services.patch`. After moving or hiding a system disk, search the log for refusals; that Safari opens proves little.

## AirDrop

- **The window opens but finds nobody.** That was three separate faults: Bluetooth advertising held back, Wi-Fi visits shorter than a channel switch, and then wrong social channels. A window that opens proves nothing; send a file and compare checksums.
- **Transfers stall while the link looks fine.** On the fast link the chip hands over the other side's data but none of its timetable frames. The timetable from before the transfer is wrong by then, and replies held back for it stop everything. Learn the slots from the data itself, and answer at once after data was heard.
- **Of every repeated frame one packet is missing.** Packets that travelled in one A-MSDU share the sequence number and the Retry bit. A duplicate check that goes by these two drops the second packet. Compare the content as well.
- **Found once, then never again.** The Mac's `rapportd` keeps its pairing connection open after the AirDrop window closes. If the route goes away, every new connection to that address and port fails at once. New ports on the tablet cure it: the driver ends `sharingd` (`sheng_awdl_contact_over` in `package/wifi/WifiAwdlCore.h`). **When** is the hard part. The first rule went by the caller's beacons, and those go on for minutes after the window: it came too late, or in the middle of a send. Now: after 30 s without any TCP or UDP frame for us; never while the fast link is up or a send window is open on the tablet (that window would stay empty for good). A renewal makes a Mac nearby call again; if it only greets, the next renewal waits 1 minute, then 2, 4 and so on. Seen at work once so far, right after the wake from a 300 s sleep; the tablet was then found in 3 s.
- **The question gets lost right after the greeting.** The link closed too early for a caller whose timetable we did not have. It is now kept 6 s after the caller's last frame, and listening goes on until 15 s after it.
- **Fast link, yet at most about 1900 frames a second.** Look for A-MPDU. Block ack offers and answers (ADDBA) are action frames; the firmware's filter (our mode 0) dropped them while the fast link was up, so the Mac stayed with A-MSDU pairs instead of 3000 to 7500 frames a second. Filter mode 8 with the buffer ring lets them in. To compare: `remote.py set airdrop 46` off, `47` mode 8 (default), `48` the old mode 1. The console line `awdl: rec` counts the pairs.
- **Nothing is acknowledged for 14 to 17 s, then all is well.** The firmware reports a kickout only then. Do not wait for it: rebuild the peer after 4 or more lost frames in a row over 1.5 s if it was heard in the last 2 s, at most every 3 s. Console: `the peer is rebuilt`.
- **Found, but no question on the screen.** The Mac waits about 30 s for `_asquic._udp` among the services on the air (AirDrop runs over QUIC). Our list of allowed services lacked it.
- **The home Wi-Fi drops during AirDrop.** Three causes: a flood of notices cut `wpa_supplicant` off; frames lost while the radio was away looked like a bad access point; and mere block ack offers of any neighbour opened the fast link again and again. The last one fits an outage of 5 minutes, but it was not provoked on purpose.
- **The send fails although all works.** The Mac gives up a question nobody answers after about 45 s. Tests must press "Accept" before that.
- **The tablet does not find the Mac.** Opening its AirDrop window makes a Mac announce itself afresh to paired devices. If it is open: look on the Mac for a stuck send (`pmset -g assertions | grep AirDrop`).
- **The tablet lists the MacBook, but the send stays at "Waiting...".** Look at the lid first: `ioreg -r -k AppleClamshellState -d1` on the Mac. Five tries went wrong with the lid closed and the Mac kept awake by a tool; its `sharingd` counts the screen as off. The question of the last one came 25 s after the lid was opened, 222 s after the press. With the lid open 2 of 2 then came within about two seconds. **The lid is not the whole story:** the first try of that day failed with the lid open. The tablet's `sharingd` was restarted between that one and the good ones, so that may have helped too; not separated. On the tablet such a send waits in "Blocking resolve on AWDL trigger browser" for `_asquic._udp`. Sends given up on stay in the tablet's `sharingd` and all arrive at once later: end `sharingd` there between tries.
- **Tests that mislead.** Five good sends within one contact prove nothing: close the window and wait between them. Restarting the tablet during a send leaves the Mac's `sharingd` stuck and old entries in its list. Ending `sharingd` and `rapportd` together on the tablet breaks receiving until a restart. A second click after "Accept" cancels the transfer. A ping from an ssh shell on the tablet to the Mac always fails (macOS's local network privacy).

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

- **A fault that appears with a new image need not be its fault.** Android hung with the new menu image; the same hang with the untouched original `boot_a` from memory cleared it within a minute. The cause was a full battery ([TROUBLESHOOTING](../TROUBLESHOOTING.md#android-hangs-with-a-full-battery)).
- Look into sibling ports and newer upstream versions first. Wi-Fi, key store, sound and AirDrop were solved there.
- Change one thing, and keep the last good image and its hash.
- Prove a cause in both directions: put the fault back and see it return. That settled the freeze.
- A number from a specification is not a measurement. By eye the screen reaches around 500 nits, not what the calculation from the LED current said.
