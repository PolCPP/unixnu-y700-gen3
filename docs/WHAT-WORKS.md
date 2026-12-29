# What works on this tablet, and how

Lenovo Legion Tab Y700 Gen 3 (TB321FU, "kirby"), 12 GB / 256 GB, stock Android 15 (ZUI 17.0.12.136), boot loader
unlocked, slot a. macOS 27.3 (26C5035r). State of 2026-12-28. "Works" means tried on the tablet, not only built.

All of it is in one version, the code in this repository, installed on the tablet since 2026-12-28. Before that a row was tried in the same code started from memory.

| Part | State | Where |
|---|---|---|
| Desktop, 8 cores, 11.1 GB of the 12 GB memory | works, Finder about 17 s after the kernel starts | `patches/xnu-12377`, `board.toml` |
| Graphics (Metal) | works, up to 903 MHz with the shared cache on; Geekbench 7's own checks passed at 834 MHz. See "The GPU stopped the whole tablet" below | `patches/nativemetal`, `patches/unixnu/mesa-upper-bound.patch`, `package/gpu` |
| 3D | six SceneKit scenes look like a Mac's (41 to 47 dB), 100 to 690 pictures a second at 1280x800; WebGL 2 and WebGPU in Brave work | `tests/3d` |
| OpenCL | works; no `printf`, async copies or image format queries | `patches/nativemetal/0007` |
| Display | 120 Hz, straight from the compositor's buffers; turning, brightness. A window dragged by a script: 0 to 3 late pictures of 119, since the compositor stays on the fastest core (37 to 98 before). Sizes other than 1280x800 start fine, their speed was not measured | `patches/ufs/0006`, `patches/gopframebuffer`, `package/power` |
| Touch | several fingers; tap, scroll, drag, pinch; places right at 0, 90 and 270 degrees | `package/input` |
| Automatic turning | works, from the motion sensor; an icon in the menu bar locks it (`defaults write local.turnscreen MenuBar -bool true`). The button for Control Center is built but **macOS does not start it**, see [llm/state.md](llm/state.md) | `package/audio/Tb321fuSensors.cpp`, `apps/turn-screen` |
| Wi-Fi | works, 93 to 150 Mbit/s measured; very slow while Finder's AirDrop window is open. Looks for a nearer access point when the link gets bad; not yet checked on purpose by walking around | `drivers/Ath12kWifi`, `package/wifi` |
| AirDrop | works in both directions with a Mac nearby. Mac to tablet about 4.4 MB/s over AirDrop's own link (0.45 and less before 2026-12-26 evening), 1.5 to 11 MB/s when macOS picks the home Wi-Fi; it chooses by itself. 10 of 10 transfers were quick once the tablet had been up for 4 to 5 minutes; **in the first minutes after a start they are slow or fail**, cause unknown. Tablet to Mac was not measured with the fast link, and nothing was sent since the deep sleep was added. To receive, the tablet must be discoverable by "Everyone". `awdl=0` switches it off | `package/wifi/WifiAwdl.cpp`, `drivers/Ath12kWifi/src/nw_awdl_bridge.c` |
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
| Front camera | works in Photo Booth, about 29 pictures a second; FaceTime not tried. Needs the sensor's settings from your own tablet, not included | `apps/webcam`, `package/camera` |
| Rear and macro camera | raw pictures only, for tests; no focus, no camera in macOS | `tests/camera` |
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
