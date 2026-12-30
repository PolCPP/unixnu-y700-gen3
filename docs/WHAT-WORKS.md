# What works on this tablet, and how

Lenovo Legion Tab Y700 Gen 3 (TB321FU, "kirby"), 12 GB / 256 GB, stock Android 15 (ZUI 17.0.12.136), boot loader
unlocked, slot a. macOS 27.3 (26C5035r). State of 2026-12-28. "Works" means tried on the tablet, not only built.

All of it is in one version, the code in this repository, installed on the tablet since 2026-12-28, the changes of 2026-12-29 up to 13:09 since then. **The AirDrop cures and the rear camera (2026-12-29 evening and 2026-12-30) are newer than the installed version:** they were tried with images started from memory, the last one `9ecf03b7`, and are not written to the tablet yet.

| Part | State | Where |
|---|---|---|
| Desktop, 8 cores, 11.1 GB of the 12 GB memory | works, Finder about 17 s after the kernel starts | `patches/xnu-12377`, `board.toml` |
| Graphics (Metal) | works, up to 903 MHz with the shared cache on; Geekbench 7's own checks passed at 834 MHz. See "The GPU stopped the whole tablet" below | `patches/nativemetal`, `patches/unixnu/mesa-upper-bound.patch`, `package/gpu` |
| 3D | six SceneKit scenes look like a Mac's (41 to 47 dB), 100 to 690 pictures a second at 1280x800; WebGL 2 and WebGPU in Brave work | `tests/3d` |
| OpenCL | works; no `printf`, async copies or image format queries | `patches/nativemetal/0007` |
| Display | 120 Hz, straight from the compositor's buffers; turning, brightness. A window dragged by a script: 0 to 3 late pictures of 119, since the compositor stays on the fastest core (37 to 98 before). Sizes other than 1280x800 start fine, their speed was not measured | `patches/ufs/0006`, `patches/gopframebuffer`, `package/power` |
| Touch | several fingers; tap, scroll, drag, pinch; places right at 0, 90 and 270 degrees | `package/input` |
| Automatic turning | works, from the motion sensor; an icon in the menu bar locks it (`defaults write local.turnscreen MenuBar -bool true`). The button for Control Center is built but **macOS does not start it**, see [llm/state.md](llm/state.md) | `package/audio/Tb321fuSensors.cpp`, `apps/turn-screen` |
| Wi-Fi | works, 93 to 150 Mbit/s measured; very slow while Finder's AirDrop window is open; after an AirDrop 1.7 to 2.2 MB/s at first and 3.9 to 4.9 MB/s 20 s later. Looks for a nearer access point when the link gets bad; not yet checked on purpose by walking around | `drivers/Ath12kWifi`, `package/wifi` |
| AirDrop | works in both directions with a Mac nearby; the times below were measured with versions started from memory. **To the tablet:** set the tablet to "Everyone". One file of 10 MB, from "Accept" until it was there: 10 of 10 in 0.5 to 2.8 s (2026-12-30, image `9ecf03b7`), the tablet found in 1 to 4 s, the question on its screen within 0.8 s. The version before (`aa3f6df7`): 13 of 14 arrived, 12 of them in 0.5 to 2.3 s, one in 6.3 s over the home Wi-Fi; the one that failed had its question left unanswered for 60 s on purpose (the Mac gives up after about 45 s). The checksums of these files were not compared. **To a Mac:** a MacBook's **lid must be open**, and the two must have been connected once with the code the Mac shows. With the lid open and no AirDrop window the question came within about two seconds in 2 of 3 sends (2026-12-30, image `9ecf03b7`); the first one of that day, before the tablet's `sharingd` was restarted, got no question within about a minute, cause unknown. The two took 12.3 and 13.8 s for 10 MB over AirDrop's own link (about 0.8 MB/s, with a pause of 3 to 5 s in each send; an older version took 30 to 56 s). One more went, probably over the home Wi-Fi, in 2.9 s. Checksums: two right, one not compared. macOS chooses the way by itself. With the lid closed the Mac still shows up on the tablet, but of 5 sends one batch of questions came late, 46 s after the last press, and one only 25 s after the lid was opened.  **After a deep sleep** of 300 s with the cable in, the Mac found the tablet in 3 s and the question came 0.3 s after the press. After a night with 28 short sleeps (cable in) two files of 10 MB arrived in 1.1 and 1.7 s. Not tried: an iPhone, a second tablet, the battery cost of the connections an idle Mac keeps open (about 5 small frames a second). `awdl=0` switches it off | `package/wifi/WifiAwdl.cpp`, `package/wifi/WifiAwdlCore.h`, `drivers/Ath12kWifi/src/nw_awdl_bridge.c`, `nw_awdl_proto.c` |
| Touch keyboard | works, typed into Terminal; its size follows the screen; needs the Accessibility permission again after each new build | `apps/touch-keyboard` |
| Bluetooth | works, keyboard paired | `package/bluetooth` |
| Speakers | work, held 18 dB below full (`audio-cap=18`) | `package/audio`, `hal` |
| Video decoder | H.264, HEVC, VP9, AV1 for QuickTime Player and Brave: 4K at 60 and jumps keep the full rate. Safari not tried. Needs the tablet's own firmware file, not included | `package/video`, `tests/video` |
| Brightness | the slider reaches the highest LED current the maker's driver uses; by eye that is around 500 nits, not measured. With automatic brightness on, macOS keeps the top third back in dim rooms; at 45 °C the driver returns to the normal maximum. The slider is brighter in the middle: half way gives the light that three quarters gave before | `package/power/Tb321fuBacklight*` |
| Automatic brightness | macOS's own, True Tone too, fed from the light sensor | `package/input`, `package/audio/Tb321fuSensors.cpp` |
| Storage | several reads and writes at once: reading 3169 MB/s, 94000 random 4 KB reads/s, writing 1930 to 1990 MB/s | `patches/ufs/0008`, `patches/ramblock/0004`, `docs/SPEED.md` |
| Closing the cover | the sensor is read; sleep by cover **not tried with a cover** | `package/power/Tb321fuCover.cpp` |
| USB accessories | a USB 3 stick works at 5 Gbit/s just by plugging it in (107 MB/s read, 33 MB/s written); tried in one socket and one way round, not yet with a hub or keyboard, nor after a start from the storage | `package/usb` |
| Microphones | both work, 48 kHz stereo; they run only while a program records | `hal`, `package/audio/Tb710fuMicHw.c` |
| Front camera | works in Photo Booth, 29.2 to 29.7 pictures a second, none late; FaceTime not tried. Needs the sensor's settings from your own tablet, not included | `apps/webcam`, `package/camera` |
| Rear camera | a second USB webcam, "Rear Camera": 29.2 to 29.7 pictures a second, none late, and switching between the two works both ways (2026-12-29). A second process of the same program (`--rear`) runs it, plugged in 3 s after macOS has opened the front one, or after 60 s. Only one camera runs at a time; a lock file sees to that. One picture was judged by eye on 2026-12-30, in weak light and in the usual landscape position: upright, not mirrored, natural colours, grain from the weak light. Near things are blurred, because nothing drives the focus motor yet. **Not tried:** the other three positions, good light, Photo Booth with two cameras. Settings as for the front one | `apps/webcam` |
| Macro camera | raw pictures only, for tests | `tests/camera` |
| Battery level, volume and power buttons | work; the battery driver only reads | `package/power` |
| Sleep and wake | deep sleep: cores, memory, graphics, display, storage, sound and Wi-Fi rest. Asleep after about 7 s; the graphics are back in 6 ms, Wi-Fi after 4 to 16 s, once 28. 15 of 15 sleeps were good, the longest 4 h 40 min, all with the cable in; then two more without it, about 30 min and 4 h. The memory rested 77 % of the time. **Battery: about 1.3 % an hour** (96 to 90 % in about 4.5 h without the cable, one measurement, read from the whole percents on the screen); an earlier step used 7.6 % an hour, the first version about 10 %. The chip's main supplies stay on. How it works: [llm/sleep.md](llm/sleep.md) | `patches/xnu-12377/tb321fu-platform-sleep.patch`, `package/power`, `package/gpu/GpuRest.h` |
| PIN lock (optional) | a PIN instead of the password on the lock screen and after a start, from the OPPO Pad Mini project; also keeps two system programs from using a core each while nobody is logged in | `apps/pin-lock` |
| Password dialogs and lock screen | work | `package/KeyStore.cpp`, `patches/submodules/AppleKeyStoreState.patch` |
| Apps tried | Zed, VS Code, T3 Code, WordCraft, PhotoCraft, DBngin (Redis, PostgreSQL), Yerd, Vorssaint, Tinycast, TablePlus | |
| Start menu (macOS or Android) | written to `boot_a`; macOS starts without a computer, desktop after 65 s. Android chosen with the volume keys, recovery and the charging screen start through it too. The menu shows for 5 seconds at every start, then macOS goes on behind a logo with a bar; after going to Android and back with the volume buttons it shows its text instead | `dualboot`, `scripts/pack-tb321fu-dualboot.py` |
| Restart and Shut Down from the menu | work: a restart is back on the desktop after 70 s; with a charger attached, shutting down ends in Android's charging screen | `package/power/Tb321fuButtons.cpp` |
| Bigger Data volume | works: 133 GB over two partitions | `patches/ramblock/0003`, `patches/ufs/0007` |

## Known faults

- Half precision numbers below 0.00006 count as zero, and 8-bit pictures are filtered with a little less precision than on Apple's
  GPUs: the Adreno 750 does both in hardware. Apple's Canny filter gives other edges in 2 % of the places.
- A kernel can keep at most 16 KB of its own arrays for each thread.
- Not translated: ray tracing (the Adreno 750 has hardware for it and the open Adreno driver uses it; only our translator does not), mesh and
  object functions, tessellation, image blocks, `bfloat`, barycentric coordinates,
  `interpolate_at_*`, `get_sample_position` and command buffers encoded by the GPU. `tests/gpu/translator/sweep.py` lists
  them again from about 930 small shaders.
- `git` and the compilers need Apple's command line tools, which ask for a licence.
- Changing the account password was not tried since the key store works.
- One memory access takes 182 ns, 101 in Android, though the memory runs at its highest clock. Cause unknown.
- 180 degrees and an unplugged charger were not tried.
- After a USB stick was unplugged and the tablet had slept, the Mac no longer saw the USB console. Restarting the port with `kern.tb321fu_usb`
  (2, then 0) brought it back. `consoleCare()` in `package/usb/Tb321fuUsbWake.cpp` should do that by itself; it has not been needed yet, so it is untested.
- After Wi-Fi is switched off and on, the first join can take about 10 s.
- The port wakes by itself when a computer or charger is plugged in and rests again 5 s after the cable is out (2026-12-29): a computer saw the
  tablet after a start from the storage, about 2 s after the port was put to rest by hand (5 of 5), and after two unpluggings. Before, a computer
  saw nothing after a start from the storage. Not tried with it: a USB stick after such a start, and a deep sleep.
- `audiomxd` and `configd` use a core each at the login window until somebody logs in: a fault of macOS, held back by the PIN lock's helper.

## Memory
- The memory outside the loader's window is adopted page by page (`patches/xnu-12377/tb321fu-memory-outside.patch`). Those pages must count as
  DRAM in `is_dram_addr`: otherwise write-combined buffers, which every window has, are mapped as device memory and apps die with
  `EXC_ARM_DA_ALIGN` in `memset`. Ordinary memory tests do not show it, `tests/gpu/surfclear.m` does.
- The kernel was sized like an iPad's: programs were stopped, smallest first, when compressed memory reached the size of the real memory, with
  most of the swap still free. `tb321fu-mac-compressor.patch` gives it a Mac's sizes (4 times the memory, 32 GB of swap) and stops only the
  largest program, and only when compressor and swap are really full.

## Faults found on the way, useful for other ports

- **The tablet never came back from a deep sleep.** The bootloader leaves the clock of the debug trace unit (QDSS) half on. Once all requests for the chip's inner network
  are gone, that network then never returns, without a message. Two messages to the always-on processor, "on" and "off", once per start, cure it. Then two more had to
  be off entirely, not only idle, before the memory could rest: the graphics with their controller, and the PCIe link of Wi-Fi. The whole story, the sequence and a way for
  other tablets: [llm/sleep.md](llm/sleep.md).

- **The GPU stopped the whole tablet.** Reading an area larger than its own cache (about 1.5 MB) at full speed, it took the tablet down within
  seconds, no fault, no message. The queues of the GPU's ports at the memory network (GEM NoC) were not in the order Linux gives them
  (`interconnect/qcom/sm8650.c`): the GPU's page-table walks waited behind its own data. `package/power/Tb321fuSystemCache.cpp` sets them when the GPU
  starts. 30 rounds of the test passed; with the old order put back it stopped at once at the same step.
- **AirDrop was never seen by others.** `bluetoothd` asks a Broadcom chip for its own advertising commands, which this chip lacks, and then holds
  every advertisement back ("Stack is not ready"). `bt_pcie_srs=2 bt-transport-override=3` make it use the standard's extended advertising
  (found by Y700-5th-Gen-macOS and onepluspad-2pro-macos); `Tb321fuBtHciShim.h` then lets the chip answer those commands itself. The Wi-Fi half
  then still missed the other device: a channel switch takes about 30 ms here, half a slot. The driver now listens for a whole round when it knows
  nobody, and tunes in ahead of each slot when it does.
- **AirDrop lost packets and waited.** Two faults of our driver, both on AirDrop's fast link. (1) While that link is up the tablet hears none of the
  other device's timetable frames, so it kept the timetable from before the transfer, often an idle one with 1 to 3 of 16 slots where the Mac really
  used 10. Replies were held back for those few slots, and the transfer stalled. Now a reply goes at once after data was heard, and each slot in which
  data was heard counts as part of the timetable for about three rounds (`nw_awdl_proto_note_heard_slot`). (2) The Mac packs two packets into one radio
  frame (A-MSDU). Both carry the same sequence number and the same Retry bit, and the duplicate check went by these two: of every repeated frame the
  second packet was thrown away. Now only a packet with the same content is dropped (`awdl_rx_sum`). With both cured, and
  the next two as well, 10 of 10 files of 10 MB took 0.5 to 2.8 s.
- **AirDrop at a quarter of its speed.** Two devices agree on sending long runs of packets (A-MPDU) with a block ack offer and its answer (ADDBA), and these
  are action frames. While the fast link was up the firmware's receive filter dropped them (our filter mode 0), so the offer was never answered, and the Mac
  stayed with pairs of packets (A-MSDU): at most about 1900 frames a second instead of 3000 to 7500. Filter mode 8, the ordinary filter plus action frames for
  us, into the ring buffer only, lets them through (`drivers/Ath12kWifi/tools/patches/ath12k-awdl-offers-while-up.patch`). It is on for the first 20 s of each stay and as long as pairs come.
- **AirDrop stood still for 14 to 17 s.** Nothing of ours was acknowledged although the Mac was heard, until the firmware itself reported the peer as lost.
  The driver now rebuilds the peer after 4 lost frames in a row over 1.5 s, if it was heard in the last 2 s, and at most every 3 s. In the ten sends above
  this happened once, and the file arrived.
- **AirDrop found nobody, or showed no question.** Several causes, one after the other; [llm/lessons.md](llm/lessons.md#airdrop) lists them. The one met
  every day: the Mac's `rapportd` keeps its connection to the tablet open after its AirDrop window has closed. If the way there is lost meanwhile, every new
  connection to the same port fails until the tablet has new ports. So the driver ends the tablet's `sharingd`, and macOS starts it again, but only after
  30 s without a single frame of a connection for us, and never while the fast link is up or somebody looks for a recipient on the tablet.
- **A wait of 5 s in `sharingd`, `BlueTool`, Control Center and AirPlay.** `libMobileGestalt` looks for a service named `AppleDiagnosticDataAccessReadOnly`, the
  factory data of a Mac, and waits 5 s when there is none. `package/power/Tb321fuBattery.cpp` publishes an empty one, and the answer comes at once. How
  much sooner things are ready after a start was not measured.
- **Three Safari helpers were refused every 10 s, our own mistake (2026-12-28 to 2026-12-29).** `patches/ufs/0009-tb321fu-internal-disks.patch` keeps
  the disk with Safari (the App cryptex) where the kernel mounted it, at a hidden path, `/System/Volumes/Preboot/Cryptexes/App`. That cured the two
  disks on the desktop, but programs from Apple carry launch constraints, and there `launchd` does not take them for system services. macOS therefore
  refused `SafariBookmarksSyncAgent`, `PasswordBreachAgent` and `guidedbrowsingd`, and tried again every 10 s. Safari itself opened, so nobody noticed.
  `patches/xnu-12377/tb321fu-app-cryptex-services.patch` lets programs that `launchd` starts from this one disk count as system services, but only while
  it is mounted read-only at that path and the storage driver checks its blocks against Apple's hashes. Then all three ran, with no refusal
  (2026-12-29, started from memory). To check: `grep "Launch Constraint Violation (enforcing)"` in the console log.
- **USB devices made by programs had a sleeping port.** They hung in the power tree below the root, not below their controller, which therefore
  never woke. `patches/submodules/ArmDTPlatform.patch` attaches each USB device to the nearest controller above it.
- **Two USB-C sockets, one controller.** The device tree has a single USB controller, signal repeater and redriver for both, so only one socket can
  carry data at a time.
- **Divisions of `short`, vanished comparisons.** Mesa's `nir_range_analysis.c` took a negative 16-bit or 8-bit number
  shifted right as positive, and bounded a wrapping product by the constant's largest multiple. `nir_opt_uub.c` tested an
  opcode after it had been rewritten. `patches/unixnu/mesa-upper-bound.patch`.
- **8-bit conversions.** `ir3_cf.c` folded a conversion to 8 bits into an instruction other conversions still read at
  more bits, and judged later uses by what an earlier one wanted. Same patch.
- **Shader cache.** The driver's cache on disk was keyed on a number written by hand, so a fixed driver kept using the
  broken shaders. It now uses the bundle's UUID (`patches/nativemetal/0008`). Before trusting a driver test, set
  `NATIVE_METAL_DISABLE_DISK_CACHE=1`.
- **Buffers over 256 MB.** An Adreno buffer descriptor reaches 2^27 elements, and the driver's elements have 2 bytes: beyond 256 MB
  writes wrapped around to the start of the buffer, without any error. Geekbench's feature matching has a buffer of 573 MB and found 44
  matches, not 180. Kernels with such buffers now use full addresses (`patches/nativemetal/0008`, `tests/gpu/bigbuf.m`).
- **Libraries of ad hoc signed programs.** The kernel's embedded configuration forces library validation on every process, so Python
  or Homebrew programs could not load their own modules. `patches/xnu-12377/tb321fu-library-validation-as-macos.patch`.
- **Scans inside branches.** Mesa parked too few lanes at a second branch out of a block, and the last lane of each group of eight lost
  its part of a prefix sum (`patches/unixnu/mesa-upper-bound.patch`).
- **`write(color, place, level)`** wrote level 0 whatever the level; gradients in compute shaders were shared by four pixels; `bias`
  was dropped outside fragment functions (`tests/gpu/pyrtest.m`).
- **Streaks in icons.** Surfaces redrawn by the processor were not cleaned from its cache before the GPU read them, and
  the other way round (`patches/nativemetal/0006`, `tests/gpu/surftest.m`, `surfback.m`).
- **Early page tables.** The boot code has 16 pages for the first table, enough for 6 GB; with more the kernel stops
  before it can print anything (`patches/xnu-12377/tb321fu-4k-bootstrap.patch`).
- **Assembly.** Apple's arm64 assembler takes `;` as the start of a comment: `"isb; mrs ..."` is only the `isb`.
  `scripts/check-tb321fu-asm.py` looks for it.
- **Interrupt controller.** The hypervisor emulates it: device registers there need plain single loads and stores.
- **Uneven frames.** The scheduler treats all cores alike, but the compositor needs twice as long on the two small ones.
  `tb321fu-fast-cores=1` keeps work off them.
- **App paths.** With the Data volume mounted without its system mark, `/Applications/X.app` resolves to
  `/System/Volumes/Data/Applications/X.app`, and apps with system extensions refuse to run "outside Applications".
  `patches/xnu-12377/tb321fu-data-volume-mark.patch`.
- **Restart with the display's address translation on** ends in the chip's emergency mode (9008, black screen). Volume Down
  and Power held 10 to 20 s leave it. The reset hook now gives the display back first.
- **A pin's address.** This device tree puts the pin controller at 0xf000000, but its pins begin at 0xf100000. A read at the wrong place
  resets the tablet at once.
- **Slow threads.** The scheduler takes all eight cores as equal, so a lone busy thread sat on the fastest one a third to half of the time.
  `patches/xnu-12377/tb321fu-prime-core.patch` moves it there: 97 to 98 %.
- **VideoToolbox.** HEVC is refused unless the decoder's list names `VTDecoderCapabilities`. Do not drain the chip in the middle of a film:
  later pictures break. Closing a session waits for ever for each picture not handed back: UniXNU-baldur's `video-hevc-cancel.md` explains
  why. The driver must return from the `dinv` call at once, hand over what is left, wait until macOS confirmed it, and only then answer
  (`endMain` in `VtHost.cpp`). `tests/video/cancel` shows the hang on a computer.
- **The Data volume's role.** Made without Apple's installer, it has no APFS role. `CacheDelete` then rejects it: the moving wallpaper's
  extension crashes 15 s after each start and the desktop turns grey. `diskutil apfs changeVolumeRole <volume> D` cures it, also on the
  mounted volume. `lab/role` takes the role away again from TWRP, should macOS not start (it did).
