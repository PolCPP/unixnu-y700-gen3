# What works on this tablet, and how

Lenovo Legion Tab Y700 Gen 3 (TB321FU, "kirby"), 12 GB / 256 GB, stock Android 15 (ZUI 17.0.12.136), boot loader
unlocked, slot a. macOS 27.3 (26C5035r). State of 2026-12-25. "Works" means tried on the tablet, not only built.

| Part | State | Where |
|---|---|---|
| Desktop, 8 cores, 9 GB memory | works, Finder about 17 s after the kernel starts | `patches/xnu-12377`, `board.toml` |
| Graphics (Metal) | works, 834 MHz step; open fault below | `patches/nativemetal`, `patches/unixnu/mesa-upper-bound.patch`, `package/gpu` |
| OpenCL | works; no `printf`, async copies or image format queries | `patches/nativemetal/0007` |
| Display | 60 Hz straight from the compositor's buffers; turning, brightness | `patches/ufs/0006`, `patches/gopframebuffer`, `package/power` |
| Touch | several fingers; tap, scroll, drag, pinch; places right at 0, 90 and 270 degrees | `package/input` |
| Automatic turning | works, from the motion sensor | `package/audio/Tb321fuSensors.cpp`, `apps/turn-screen` |
| Wi-Fi | works | `drivers/Ath12kWifi`, `package/wifi` |
| Bluetooth | works, keyboard paired | `package/bluetooth` |
| Speakers | work, held 18 dB below full (`audio-cap=18`) | `package/audio`, `hal` |
| Microphones, cameras | off | |
| Battery level, volume and power buttons | work; the battery driver only reads | `package/power` |
| Sleep and wake | work, also automatic sleep | `patches/xnu-12377/tb321fu-platform-sleep.patch`, `package/power/Tb321fuSleep.cpp` |
| Password dialogs and lock screen | work | `package/KeyStore.cpp`, `patches/submodules/AppleKeyStoreState.patch` |
| Apps tried | Zed, VS Code, T3 Code, WordCraft, PhotoCraft, DBngin (Redis, PostgreSQL), Yerd, Vorssaint, Tinycast | |
| Start menu (macOS or Android) | both choices start from memory with `fastboot boot`; **not yet written to `boot_a`** | `dualboot`, `scripts/pack-tb321fu-dualboot.py` |
| Bigger Data volume | passes its tests on a computer; **not yet started on the tablet** | `patches/ramblock/0003`, `patches/ufs/0007` |

## Known faults

- Geekbench 7's Metal "Feature Matching" part ends with a result its own check refuses (44 where the processor gets
  180). Random kernels (`tests/gpu/fuzz`) agree with the processor, so the cause is still open. The driver has since
  been corrected for the smaller threadgroups at the end of an uneven grid (`patches/nativemetal/0008`,
  `patches/unixnu/mesa-upper-bound.patch`, tested by `tests/gpu/feattest.m`). That change builds and its checks pass on a
  Mac, but neither the checks nor Geekbench have run with it on the tablet yet.
- Not translated: ray tracing, mesh and object functions, tessellation, image blocks, `bfloat`, barycentric coordinates,
  `interpolate_at_*`, `get_sample_position` and command buffers encoded by the GPU. `tests/gpu/translator/sweep.py` lists
  them again from about 930 small shaders.
- `git` and the compilers need Apple's command line tools, which ask for a licence.
- Changing the account password was not tried since the key store works.
- 180 degrees and an unplugged charger were not tried.

## Faults found on the way, useful for other ports

- **Divisions of `short`, vanished comparisons.** Mesa's `nir_range_analysis.c` took a negative 16-bit or 8-bit number
  shifted right as positive, and bounded a wrapping product by the constant's largest multiple. `nir_opt_uub.c` tested an
  opcode after it had been rewritten. `patches/unixnu/mesa-upper-bound.patch`.
- **8-bit conversions.** `ir3_cf.c` folded a conversion to 8 bits into an instruction other conversions still read at
  more bits, and judged later uses by what an earlier one wanted. Same patch.
- **Shader cache.** The driver's cache on disk was keyed on a number written by hand, so a fixed driver kept using the
  broken shaders. It now uses the bundle's UUID (`patches/nativemetal/0008`). Before trusting a driver test, set
  `NATIVE_METAL_DISABLE_DISK_CACHE=1`.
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
  `patches/xnu-12377/tb321fu-data-volume-mark.patch`, built but not yet started on the tablet.
- **Restart with the display's address translation on** ends in the chip's emergency mode (9008, black screen). Volume Down
  and Power held 10 to 20 s leave it. The reset hook now gives the display back first.
