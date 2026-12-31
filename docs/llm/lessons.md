# Lessons

Each of these cost hours once. Symptom first, then cause.

## Registers and hardware

- **A driver faults or resets on a harmless-looking register access.** The hypervisor emulates the interrupt controller and the SMMU. Use one plain `ldr` or `str` per access, no writeback, no pairs, no `memcpy`.
- **Reading a wrong pin address resets the tablet at once.** The pins begin `0x100000` after the address in the device tree.
- **Memory shared with the DSP panics in `memset`.** It is device memory: only aligned single accesses.
- **A PLL set up a second time stalls the tablet.** Check first whether it runs. True for the camera's PLL0.
- **Camera writer waits for ever.** Its memory network needs a handshake (`0xac1305c`, answer at `0xac13060`) while the ICP, ICP-AHB and NRT clocks run. The writer needs its address again for each picture.
- **The camera's picture is two pictures old.** The writer queues the addresses it is given. The one named last is not the one just filled: compare each place's last line with the time before (no two pictures have the same noise).
- **Someone's charge limit uses property `0x18`.** Do not copy it: it writes the power chip's permanent memory. `0x1c` with 0 or 1 pauses and resumes charging and is kept only in the charger firmware's working memory; read it back with operation `0x60`, because a message can get lost ([safety.md](safety.md)).
- **Bulk reads of unknown ranges stall.** Read one register at a time, and print its name first, so the last line names the culprit.
- **Host mode finds no USB device.** The repeater between PHY and socket learns its role only when both start: reset it with the PHY. With a USB 3 drive already plugged in, start USB 3 first.
- **The whole tablet stops under graphics load, no message.** Queue order at the memory network, see `package/power/Tb321fuSystemCache.cpp`. Compare such settings with Linux's drivers for the same chip before you suspect voltages.

## Sleep

The full story is in [sleep.md](sleep.md). The ones that hold elsewhere too:

- **The tablet never comes back from a deep sleep, no message.** It may hang before your first instruction, in requests the hardware sends by itself. Find out first whether it hangs going in or coming out.
- **A leftover of the bootloader** (the debug trace clock, half on) made a network of the chip refuse to restart. Linux cures it by accident. When Linux can and you cannot, on the same tablet, halve Linux's drivers.
- **"Idle" is not "off".** A PCIe link without traffic and a graphics controller without work both kept the memory from coming back.
- **A sleep that "woke" is not a good sleep.** Test each device, and the second and third sleep.
- **A device used hours ago freezes the next sleep.** The camera's program stopped the pictures, not the camera. "Stopped" is not "off": check power switch, clocks, network and requests, and put back what the firmware had asked for. Test each sleep after each device was used ([sleep.md](sleep.md#the-camera-left-on)).
- **An old fault in a status register looks like a new one.** Clear it before you test.
- **Falling asleep takes exactly about 28 or 30 seconds.** That is a time limit: some program or driver did not answer. `pmset -g log` names it. Once it was 15.8 s, and the name was "AirPort configd plug-in": a scan our driver kept until the wake. Answer every request before you go down.
- **A press of the button does nothing, once in a while.** It came while the system was falling asleep, or in a wake that macOS took for its own. An interrupt that only says "awake" is not enough: keep the press as a wish and ask until the screen is on, with an end. Such moments are rare by hand: play them on a computer with a pretended clock (`tests/wakepress`).
- **After a good sleep one core stays busy.** Look at the load of each core some minutes after every sleep test, not only at whether the devices are back. The first real press after 30 minutes was right, and in its log one core was 98 % busy: our own Wi-Fi thread, see below.
- **A sleep test that passes may have tested another sleep.** `set deep N` over the cable replaces the everyday depth (115, from `tb-sleep=1`) until the next start. So `set deep 0` at the end of a test does not put things back: it leaves deep sleep **off**, and the next test is a light one and "passes". The log tells: `[TB321FU-SLEEP] deep 0:` in place of `deep 4100c344:`. With `set deep 3` the line looks right, but the memory never rests: `memory 0 times 0 ms`. After such a test restart, or `set deep 115`, and look at the memory's time in the line `rested`.

## Kernel

- **`isb; mrs ...` does only the `isb`.** Apple's arm64 assembler takes `;` for a comment. Use `\n\t`. `scripts/check-tb321fu-asm.py` finds it.
- **Strange panics after adding a kernel option.** Drivers were built with the old structure layout. Build twice.
- **No output at all with more than 6 GB.** Too few early page tables (`tb321fu-4k-bootstrap.patch`).
- **Apps die with `EXC_ARM_DA_ALIGN`.** Adopted memory must count as DRAM in `is_dram_addr`. Ordinary memory tests do not show it, `tests/gpu/surfclear.m` does.
- **"No room for ... bytes in __PRELINK_TEXT".** The room for the kernel's texts and constants is full. Large tables go to `__DATA_CONST` (`drivers/Ath12kWifi/shim/tables_in_data.h`). Assertions carry the full path of their source file: `-fmacro-prefix-map` (`patches/unixnu/kernel-file-names.patch`) gave about 30 KB back, and the builder's folder names are out of the kernel too.
- **The login screen comes up, then no Finder, no Dock, no menu bar.** Seen with image `387e22d3`: Screen Sharing gave no greeting any more, and after the login the desktop stayed empty while services ran and the processor was idle. It held `erhai-persona-pidinfo-audit-token` from Nothing1024's repository, **as changed by us** (the permission check came before the lookup of the process). An image without that patch and otherwise the same is well. One image each. What exactly waits, and whether the unchanged original does the same, is not known. The patch is not here.
- **A program dies with SIGBUS for no reason, very rarely.** On a kernel with 4 KB pages an interrupted read of the shared system library counted as an error of the page. `tb321fu-shared-region-pager-interrupted-peek` takes it again and counts it in `vm.shared_region_pager_slid_again`. A test on a computer shows the fault in the old code and none in the new; whether it ever struck this tablet is not known.
- **Kernel functions called with only some interrupts masked** break in odd ways. Use `ml_set_interrupts_enabled`.
- **A lock-free "already woken" flag can silence everybody.** If a thread sets it and loses its core before it wakes the worker, all others see the flag and stay quiet for that time. Count the waiting threads under the lock instead (`patches/ufs/0008`).
- **A restart ends in emergency mode (9008).** The display's address translation was still on. The reset hook gives it back first; a real hang can still end there.
- **Setting a sysctl never returns, one core is at 100 %, the log grows by millions of lines.** The handler returned `EAGAIN`. The kernel's `userland_sysctl` calls a handler again for that number, without an end. **A sysctl handler must never return `EAGAIN`, which is also `EWOULDBLOCK` (35, what `msleep` gives after its time limit), and never a negative number:** -1 is `ERESTART`, the whole call begins again; -2 is `EJUSTRETURN`, the caller sees no error. Take `EBUSY`, `ECANCELED` or `ETIMEDOUT`. Our refusal of `kern.tb321fu_ipi=1` did this: about ten million lines. Bluetooth's handler had the same trap after its time limit and is corrected.
- **A note in the source "does nothing on this board" may be about another board.** Private interrupts between the cores were ruled out by such a note; a test of ten milliseconds showed that they work. Test it, with a way back.
- **macOS stops programs although swap is free.** Limits of an iPad. See `tb321fu-mac-compressor.patch`.
- **Logins loop, `usermanagerd` dies.** `persistent_data = true` is missing in `board.toml`.
- **Timers of Swift programs come later the longer the tablet runs.** Apple's libraries hold a fixed 24 MHz; the chip counts 19.2 MHz. The delay is a quarter of the uptime, so a test right after the start sees nothing. Cure: `tb-clock=1`.
- **A page of Apple's that the kernel changes in memory is thrown out and read again.** With 4 KB pages the kernel notes checked pages and would take the unchanged one for good, or refuse the changed one. See `tb321fu-timebase-lasting.patch`.

## macOS

- **A refused service is worse than a missing one.** If the kernel forbids a service that `launchd` has announced, `launchd` tries it again every 10 s and keeps the requests: everybody who asks waits for ever, without a message. Put something in its place that closes the connection at once. Look in `launchd`'s log for `Service could not initialize`, and ask each such service with a time limit (`tests/ask.c`). Here it was `powerd`, once an hour ([WHAT-WORKS](../WHAT-WORKS.md#faults-found-on-the-way-useful-for-other-ports)).
- **All is well after the start, and an hour later something hangs.** macOS has work it does once an hour or once a day (`xpc_activity`). A test of ten minutes never meets it. Leave each new version running for at least 95 minutes and then ask: `pmset -g batt`, Screen Sharing.
- **Who hangs is not who is at fault.** Find the last line the silent program wrote and look what it asked for just before.
- **Compare your packing script with the upstream one.** The stand-in had been in UniXNU all the time, and its own script packs it. Ours was a copy of the idea, not of the list.
- **A setting is missing in System Settings.** macOS may decide once, at the start of an agent, whether the hardware has it. A driver that appears seconds later comes too late: say it in the device tree (`supports-lotx` for the charge limit).
- **Setup Assistant shows nothing.** It never draws here; `package/account/account.sh` makes the account.
- **A program is killed at once.** Its code hash is not in the trust cache. Each rebuild has a new hash. This also holds for the sound plug-in and the webcam program.
- **A rebuilt app has lost its permissions.** Ad hoc signatures change with each build; the user must allow it again.
- **`plutil -replace` on an item of a list inserts.** The new item lands before the old one, which stays. Remove the item, then insert, and look at the result.
- **`defaults import` never removes.** Keys that are not in the file stay as they are. To go back to an earlier state, delete the added keys one by one.
- **The desktop turns grey after 15 s, the wallpaper crashes.** The Data volume has no APFS role. `diskutil apfs changeVolumeRole <volume> D`.
- **Programs with system extensions refuse to run "outside Applications".** Data volume mark, see `patches/xnu-12377`.
- **A USB device made by a program is found but stays off.** It asked for 500 mA; the port gives 496. Also: a setup packet is answered with length 0, and `AppleUSBUserHCI` must be among the kernel's drivers.
- **A webcam or other program dies with an illegal instruction.** The cores have SVE, macOS does not switch it on. Build with `+nosve+nosve2`.
- **`audiomxd` and `configd` use a whole core at the login window.** A fault of macOS: `audiomxd` asks again without a pause when `audioaccessoryd` is not running. The PIN lock's helper holds it back until somebody logs in (`apps/pin-lock`, from the OPPO project): 64 % became about 4 %.
- **`sharingd`, `BlueTool`, Control Center or AirPlay stand still for 5 s.** `libMobileGestalt` waits that long for a service named `AppleDiagnosticDataAccessReadOnly`. An empty one is enough (`package/power/Tb321fuBattery.cpp`); the lookup then fails at once.
- **Dragging a window is uneven at 120 Hz.** Pictures came late when the compositor's thread changed cores. Bound to the fastest core (`tb321fu-prime=3`): 0 to 3 late of 119, before 37 to 98.
- **System disks in the Finder's sidebar.** Hidden mounts keep them off the desktop, not out of the sidebar. "Remove from Sidebar"; never eject them, one of them is the running system.
- **Helpers of Safari are refused every 10 s, "Launch Constraint Violation (enforcing)".** Launch constraints look at where a program lies. We had kept the App cryptex at its hidden mount point (`patches/ufs/0009`), and `launchd` takes only what is on the system volume itself for a system service. Cure: `patches/xnu-12377/tb321fu-app-cryptex-services.patch`. After moving or hiding a system disk, search the log for refusals; that Safari opens proves little.

## AirDrop

- **The window opens but finds nobody.** That was three separate faults: Bluetooth advertising held back, Wi-Fi visits shorter than a channel switch, and then wrong social channels. A window that opens proves nothing; send a file and compare checksums.
- **Transfers stall while the link looks fine.** On the fast link the chip hands over the other side's data but none of its timetable frames. The timetable from before the transfer is wrong by then, and replies held back for it stop everything. Learn the slots from the data itself, and answer at once after data was heard.
- **Of every repeated frame one packet is missing.** Packets that travelled in one A-MSDU share the sequence number and the Retry bit. A duplicate check that goes by these two drops the second packet. Compare the content as well.
- **Found once, then never again.** The Mac's `rapportd` keeps its pairing connection open after the AirDrop window closes. If the route goes away, every new connection to that address and port fails at once. New ports on the tablet cure it: the driver ends `sharingd` (`sheng_awdl_contact_over` in `package/wifi/WifiAwdlCore.h`). **When** is the hard part. The first rule went by the caller's beacons, and those go on for minutes after the window: it came too late, or in the middle of a send. Now: after 30 s without any TCP or UDP frame for us; never while the fast link is up or a send window is open on the tablet (that window would stay empty for good). A renewal makes a Mac nearby call again; if it only greets, the next renewal waits 1 minute, then 2, 4 and so on. Seen at work once so far, right after the wake from a 300 s sleep; the tablet was then found in 3 s.
- **The question gets lost right after the greeting.** The link closed too early for a caller whose timetable we did not have. It is now kept 6 s after the caller's last frame, and listening goes on until 15 s after it.
- **Fast link, yet at most about 1900 frames a second.** Look for A-MPDU. Block ack offers and answers (ADDBA) are action frames; the firmware's filter (our mode 0) dropped them while the fast link was up, so the Mac stayed with A-MSDU pairs instead of 3000 to 7500 frames a second. Filter mode 8 with the buffer ring lets them in. To compare: `remote.py set airdrop 46` off, `47` mode 8 (default), `48` the old mode 1. The console line `awdl: rec` counts the pairs.
- **Sending is slow although nothing is lost.** Look at how many packets share a frame. Without a block ack session this chip merges up to 122 by itself (4600 to 12200 packets a second), with one it merged none (709 to 1236). The opposite of what the standard suggests: measure both. Default 61: no offers of our own when somebody sends, and the peer is rebuilt if a session appears. A chip queue of 256 packets at most keeps the rest where the driver can still decide.
- **The Mac is there, but not heard.** Outside its fast stay a Mac is heard on channel 6 only, in slot 8 of 16. Listening on the data channel finds nothing. A round of a quarter of a second at the right place beats a whole one of 1.4 s.
- **A stay opened earlier spoils the send.** While other sends took 1.2 s, one took 9.3 s: the fast link was already up when the send window opened, and it had a block ack session. A stay that is already there now becomes a sending one as soon as a connection starts.
- **Frames thrown away as damaged that are not.** On 5 GHz a Mac's frames end in one or two zero bytes more than their pieces add up to. The console said it: `bad st3 len1373 ... 2 left`. Print why a frame is refused, and count.
- **The second send waits, the first did not.** The fast link had gone down after 6 quiet seconds, and only the other side could open it, which had nothing to say. Let your own waiting frame open it, with a limit: 6 s without an answer, then a rest of 2 to 32 s.
- **Every join fails with "authentication timed out", scans are fine.** The Wi-Fi chip has crashed and was restarted, but the send queues stay stopped: scans are done by the firmware alone and prove nothing. Try each way back on purpose (`remote.py set airdrop 99`), also with Wi-Fi switched off at different moments of the chip's restart; the plain case came back long before the others did.
- **A Mac asks for our address and hears nothing.** One mDNS question to everybody, one answer to everybody, neither acknowledged; the next question comes after 1, 3, 9 and 27 s. The driver has code to repeat macOS's own answer, **switched off, since it never ran on the tablet**. First it looked for `_airdrop` in plain letters, but on the air well-known names are two-byte codes, and since macOS 27 AirDrop is `_asquic`. With that repaired it still never began, reason not known. The good sends since then are therefore no proof for it. **A cure that is silent may not be running: let it print a line when it acts, and look for that line before you believe the result.**
- **The driver's thread never sleeps, the tablet is warm.** It asked "is there work?" and a queued frame said yes, but the code that empties that queue ran only while the fast path was up. **The question whether there is work and the code that does it must have the same condition,** and what waits needs an age limit. Count the rounds of such a loop and print them (`passes=` in the line `heartbeat`): 30,000 in 30 s is the most that a wait of 1 ms allows. `restless=` counts the rounds without a wait and should stay small (58 to about 1,100 here).
- **Nothing is acknowledged for 14 to 17 s, then all is well.** The firmware reports a kickout only then. Do not wait for it: rebuild the peer after 4 or more lost frames in a row over 1.5 s if it was heard in the last 2 s, at most every 3 s. While we send, 0.6 s of silence are enough. Console: `the peer is rebuilt`.
- **Found, but no question on the screen.** The Mac waits about 30 s for `_asquic._udp` among the services on the air (AirDrop runs over QUIC). Our list of allowed services lacked it.
- **The home Wi-Fi drops during AirDrop.** Three causes: a flood of notices cut `wpa_supplicant` off; frames lost while the radio was away looked like a bad access point; and mere block ack offers of any neighbour opened the fast link again and again. The last one fits an outage of 5 minutes, but it was not provoked on purpose.
- **The send fails although all works.** The Mac gives up a question nobody answers after about 45 s. Tests must press "Accept" before that.
- **The tablet does not find the Mac.** Opening its AirDrop window makes a Mac announce itself afresh to paired devices. If it is open: look on the Mac for a stuck send (`pmset -g assertions | grep AirDrop`).
- **The tablet lists the MacBook, but the send stays at "Waiting...".** Look at the lid first: `ioreg -r -k AppleClamshellState -d1` on the Mac. Five tries went wrong with the lid closed and the Mac kept awake by a tool; its `sharingd` counts the screen as off. The question of the last one came 25 s after the lid was opened, 222 s after the press. With the lid open 2 of 2 then came within about two seconds. **The lid is not the whole story:** the first try of that day failed with the lid open. The tablet's `sharingd` was restarted between that one and the good ones, so that may have helped too; not separated. On the tablet such a send waits in "Blocking resolve on AWDL trigger browser" for `_asquic._udp`. Sends given up on stay in the tablet's `sharingd` and all arrive at once later: end `sharingd` there between tries.
- **Do not restart `sharingd` between test rounds.** It takes a new host name each time, and the Mac goes on asking for the old one, so the next send fails through the test itself. The console now says when the host name in our frames changes (only a sign for it, never the name).
- **Tests that mislead.** Five good sends within one contact prove nothing: close the window and wait between them. Restarting the tablet during a send leaves the Mac's `sharingd` stuck and old entries in its list. Ending `sharingd` and `rapportd` together on the tablet breaks receiving until a restart. A second click after "Accept" cancels the transfer. A ping from an ssh shell on the tablet to the Mac always fails (macOS's local network privacy).

## Graphics

- **A test that draws nothing need not be a fault of the drawing.** The first draw encoded by a shader was missing because the argument encoder did not know command buffers and answered nil; the shader then got no address and wrote nothing. Check first that the parts before the chip did their work (`0030`).
- **Finished jobs reported as failed.** A block that runs later on another queue read a time by reference from the function that made it, which had returned. Give such a block its own copy (`0027`).
- **x16 is free after a call, not after a jump.** The script that rewrites the Rust code's jumps sent both through a helper that uses x16. It did no harm until the compiler kept a value there. After every build of the driver run `tests/gpu/x16.py`.
- **Right, but two hundred times too slow.** A function with a big buffer is translated a second time, and that variant had lost one setting, the size of the group. The results were right, so no test complained. Give every variant all settings of the first, and let tests print times (`0037`).
- **The time of a job must not hold the wait for others.** Our divider of ray jobs took the wait behind a foreign job for its own time and made its jobs smaller and smaller (`0042`).
- **An error that comes hundreds of thousands of times has one cause before it.** After a page fault every request for memory fails. Look for the first fault, not at the flood (`0045`).
- **A driver fix changes nothing.** The shader cache on disk. Test with `NATIVE_METAL_DISABLE_DISK_CACHE=1`.
- **Two graphics chips disagree.** Run the kernel on the processor and let that decide (`tests/gpu/fuzz/cpu.py`).
- **Writes beyond 256 MB land at the start of a buffer.** Descriptor limit, `tests/gpu/bigbuf.m`.
- **Streaks of an older picture.** Missing cache cleaning, in either direction: `surftest`, `surfback`.
- **Screen sharing breaks after a driver change.** It uses OpenCL. Keep the cable open as a second way in.
- **The desktop stands still for good after heavy work, but the console goes on.** Look for `metal fault` and `metal hung job` in the log. Up to `33434709` one job of more than 1 to 1.5 s was taken for a hang and cost everybody the graphics. A driver's "restart" hook that only returns an error is worth looking for in other ports.
- **"No progress" may only mean "one long job".** The check sees the command processor, not the shaders. So divide long work in the driver, by measured time: the cost of a ray differs a thousandfold between scenes.
- **A core that hangs is not reset under a running controller.** Stop it, empty its way to the memory, let the controller take the power. If requests are still under way, reset nothing.
- **Say what a test compares with what.** Two programs with the same walk agree also when the walk is wrong. Only the Mac's results, or answers known beforehand, are a judge.
- **A job nobody waits for and one a program waits for want different paths.** A second thread that hands the work over helps the first and delays the other. The driver now learns it for each queue: four waits in a row, and the waiting program's own thread hands over (`patches/nativemetal/0012`). A wrong guess makes the next try rarer. Compare on an idle tablet and under load: 17 to 20 % sooner became 1 to 3 %.
- **A driver built without unwind tables must not stand between an app and an exception.** The exception cannot pass its frame, and the app ends although it has a handler. End such a hook in a tail call (`[[clang::musttail]]`).
- **An app draws nothing although its picture has a right format.** The format of the pipeline must be that of the picture. If a driver swaps one, it must swap both; here a pipeline for format 94 drew nothing into a picture of format 80 (`patches/nativemetal/0018`).
- **A rare case can make every program longer.** With curves in the walk, a shader whose types are not known when it is compiled grew up to five times (22,400 to 109,440 bytes). Look at the length of generated code after each new feature, not only at the answers. Now only a shader that could really ask for curves gets them (`patches/nativemetal/0020`).
- **A test that is too general stops testing the ordinary case.** `sem` read its types from a buffer, so with curves it always took the long walk and never the one apps get. It now does both.
- **The chip's ray instruction** has traps of its own: [ray-hardware.md](ray-hardware.md#traps).
- **Look at the test before you blame the picture.** A scripted swipe sent 57 to 60 finger places a second to a panel with 120 pictures. By our estimate that alone was about 150 of the 231 to 274 late pictures of a scrolling test: there was nothing new to draw. `remote.py glide` moves the finger inside the tablet's kernel, 120 times a second as the touch chip does.
- **Many short rounds beat a few long ones.** With 70 pictures a round, 51 against 58 % says little. The same setting against itself gave 2.8 and 8.4 % missed refreshes over 8 pairs: a single series that differs by less than about 10 points proves nothing by itself. Read the causes `late.py` names, and repeat. `tests/display/series.py` takes pairs in random order and says how large a difference could still hide. "No difference seen" is worth nothing without that figure.
- **Before you measure a switch, prove that it acts.** `beat`, `warm` and the recording first waited for the display driver's tick. macOS asks nobody for that tick, so it never came, and "no difference" would have been the result. Now the kernel finds the panel's clock from the pictures it sees (`package/power/PanelBeat.h`), and `tests/latetrace.py` calls the real sources only the way the tablet does.
- **A speed governor must be woken by the event.** Our first one looked every 100 ms and was always too late. The new one is told by the finger and by the job, goes straight to the top, and comes down only when nothing runs (`package/gpu/GpuCurve.h`).
- **Compare speed after a sleep as well as after a start.** Our figures were always taken after a start, so a loss of up to 25 % after every deep sleep stayed unseen for three days. It looked like heat at first; it was still there after the tablet had rested, and switching one part at a time (curve, shared cache) changed nothing. What was left were registers that only the start writes. See [sleep.md](sleep.md#waking).
- **Measure what a part can save before you make it save.** Switch it off whole for 20 s: the graphics took 0.49 W at rest, and that is the most any trick in them can bring (`tests/power/consumers.py graphics`). Let the battery rest meanwhile (`bypass 1`), or its charging is in the figures.

## Working with the tablet

- **It "crashed", but it was asleep.** Look at the uptime first.
- `remote.py stay N` replaces the time left. `stay 5` restarts five minutes later.
- **Typed text went into the Finder** and began renaming a file. `tab.sh` types only when Terminal answers.
- **The menu we had turned across was upside down.** Across has two directions. This tablet is held with the panel's top to the left, which is also how macOS shows its picture; we had drawn for the top to the right. Ask how the device is held, or go by what the system itself shows. The logo, the menu and the kernel's bar must turn together (`dualboot/main.c`, `splash.h`, `art.m`, `package/Display.cpp`).
- **Places on the screen:** `remote.py click` counts on the upright panel. For a spot (x, y) of the sideways picture use (y, 1-x).
- **Never mix scripted touches with a real finger.** macOS saw 240 touches a second and hung.
- **A magnet lying on the glass counts as a finger,** and the tablet does not fall asleep for a finger. Hold it at the edge, and look at `kern.tb321fu_cover_state`.
- **TWRP drops USB once, about 12 s after its start.** Wait, or a transfer breaks.
- **fastboot hears nothing after a broken transfer.** `lab/fbunstick.m`.
- **Listing `~/Downloads` on the tablet hangs.** macOS asks for permission on its screen.
- **The first screen picture after a start is black.** Ask again.
- **zsh:** quote patterns; an unmatched one is an error.

## Method

- **Compare like with like: before a sleep, or after one.** Eight threads were about 5 % faster after a deep sleep, because a slow core joined in. It looked as if a new version were slower ([state.md](state.md#not-a-slowdown-eight-threads-before-and-after-a-sleep)).
- **The sum of all threads is not the speed people feel.** With the small cores the sum is 9 % higher, but a job in equal parts that waits for the last one is much slower. Measure both, `tests/speed.c` and `tests/join.c` ([SPEED.md](../SPEED.md#the-two-small-cores)).
- **Wait until macOS is calm after the login.** One core alone gave 922 to 991 while it was busy, 1,005 to 1,016 afterwards, in every version.
- **A fault that appears with a new image need not be its fault.** Android hung with the new menu image; the same hang with the untouched original `boot_a` from memory cleared it within a minute. The cause was a full battery ([TROUBLESHOOTING](../TROUBLESHOOTING.md#android-hangs-with-a-full-battery)).
- Look into sibling ports and newer upstream versions first. Wi-Fi, key store, sound and AirDrop were solved there.
- Change one thing, and keep the last good image and its hash.
- Prove a cause in both directions: put the fault back and see it return. That settled the freeze.
- A number from a specification is not a measurement. By eye the screen reaches around 500 nits, not what the calculation from the LED current said.
