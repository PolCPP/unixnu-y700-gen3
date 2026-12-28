# Hardware facts

For the TB321FU with 12 GB and 256 GB. Addresses are physical. The first source to check is always `dts/tb321fu.dts`, then the driver named here.

## The tablet

| Part | Fact |
|---|---|
| Chip | SM8650 (Snapdragon 8 Gen 3), 8 cores: 0 and 1 small, 2 to 4 and 5 to 6 middle, 7 the fastest |
| Graphics | Adreno 750, chip id `0x07090100`; steps 231 to 903 MHz |
| Chip grade | printed at the start as `feature code`. With code 1 Android allows only 720 MHz; the driver does not check |
| Memory | 12 GB LPDDR5X; macOS sees 11.1 GB |
| Screen | 1600 x 2560, upright by nature; driven at about 119.4 Hz; two display interfaces |
| Touch | NT36523N, no flash: the driver loads its firmware from the add-on; 120 reports a second |
| Wi-Fi and Bluetooth | WCN7850: PCIe for Wi-Fi, serial line for Bluetooth |
| Speakers | two AW88461 amplifiers |
| Microphones | two, on inputs AMIC1 and AMIC4 of the WCD9395 |
| Backlight | KTZ8866, by I2C |
| Cameras | front SC820CS, rear GC13A0, macro SC202CS; supplies from a WL2868C |
| USB | two USB-C sockets, **one** controller (DWC3), one eUSB2 repeater, one PS5169 signal chip |
| Battery, sockets | behind the audio DSP (PMIC GLINK, UCSI) |

## Addresses

| Block | Address | Where used |
|---|---|---|
| Display memory at the start | `0xd5100000`, `0x2b00000` long | `dualboot/main.c`, `board.toml` |
| Display controller | `0x0ae00000` | `package/Display.cpp` |
| Graphics | `0x03d00000`; GMU `0x03d6a000`; its clocks `0x03d90000`; its SMMU `0x03da0000` | `package/gpu/Gpu.cpp` |
| Video decoder | `0x0aa00000`; its clocks `0x0aaf0000` | `package/video` |
| Camera clocks | `0x0ade0000` | `apps/webcam/camera.c` |
| Clock controller (GCC) | `0x00100000` | several |
| Pins (TLMM) | first pin at `0x0f100000`, `0x1000` each | the device tree's node says `0xf000000`: **add `0x100000`** |
| Main SMMU | `0x15000000` | `*Smmu*` |
| Interrupt controller | `0x17100000` | emulated by the hypervisor |
| Power votes (RSC) | `0x17a20000`; command database `0x81c60000` | `QcomRpmh` |
| Counters of rest (chip, main supply, memory) | `0x0c3f0000`; recorder of who keeps the chip up `0x0c320000` | `package/power/Tb321fuChipSleep.h` |
| Graphics' clocks from GCC and base supply | `0x00171010`, `18`, `154`; `0x03d99108` | `package/power/Tb321fuGraphicsOff.h` |
| Storage controller; its clocks | `0x01d84000`; `0x00177000` | `package/power/Tb321fuUfsPark.h` |
| Timer beside the cores | `0x17420000`, frame 0 at `0x17421000` | `package/power/Tb321fuChipSleep.h` |
| Core speeds (EPSS) | `0x17d91000`, `0x1000` per group | `package/power/Tb321fuCpuFreq.cpp` |
| System cache (LLCC) | `0x25000000`, 12 MB in four banks | `package/power/Tb321fuSystemCache.cpp` |
| Shared memory with other processors | `0x81d00000`, 2 MB | `package/audio/QcomSmem.c` |
| Audio DSP's memory | `0x9df00000` | `package/audio/Tb710fuAdsp.cpp` |
| USB controller | `0x0a600000`; fast PHY `0x088e8000` | `package/usb` |
| PMIC bus (SPMI) | `0x0c400000` | `package/power/Tb321fuButtons.cpp`, `dualboot/main.c` |

## Storage

`sda`, blocks of 4096 bytes, 60884992 in all. Partitions of the tablet this was made on:

| Partition | Blocks | Use |
|---|---|---|
| `userdata` | 3613096 to 23144447 | Android |
| `unixnu_ext` | 23144448 to 34670335 | macOS Data, second part |
| `unixnu` | 34670336 to 60884986 | macOS system, then Data |

`board.toml` `[userdata]` holds the bounds of `unixnu`. The kernel log's window sits at the end of it; `lab/crashlog.sh` reads it from TWRP. More: [../STORAGE.md](../STORAGE.md).

## Limits to respect

| What | Limit |
|---|---|
| Graphics | 95 °C, then slower; up again below 90 °C |
| Speakers | 18 dB below full |
| Backlight | normal maximum again when the battery side reaches 45 °C |
| Boot image | 96 MiB partition, 87547904 bytes for kernel and payload |
| One USB device made by a program | may ask for at most 496 mA |
