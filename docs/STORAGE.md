# Storage: Android and macOS side by side

All numbers are 4 KiB blocks of the first UFS disk (`sda`).

| Partition | Blocks | Size | Used by |
|---|---|---|---|
| `userdata` (sda16) | 3613096..23144447 | 80.0 GB | Android |
| `unixnu_ext` (sda18) | 23144448..34670335 | 47.2 GB | macOS, second part of the Data disk |
| `unixnu` (sda17) | 34670336..60884986 | 107.4 GB | macOS: system images, then the Data disk |

macOS was installed in `unixnu` first. The space taken from Android later lies in front of it, so instead of moving
macOS, the storage driver puts the new blocks behind the old ones:

- `patches/ufs/0007` finds `unixnu_ext` by name and gives the driver a write window that ends at its borders. The kernel
  refuses to write anywhere outside its own windows, whatever asks for it.
- `patches/ramblock/0003` keeps every existing page where it is. The header, the larger page map and the extra pages live
  in `unixnu_ext`. The first start copies the old map, then writes the new header, then retires the old one; a loss of
  power at any point leaves one valid copy.
- `package/LaunchDaemons/org.unixnu.tb321fu.growdata.plist` grows the APFS container into the larger disk, once.

After that first start, kernels without these patches stop with a clear message and write nothing. To go back, restore the 641
blocks of the old header and map from a backup taken before.

`scripts/ufs-cases/DataExtension.cpp` tests this on a computer: every page, three power losses, random transfers.

## Changing the table

`lab/split.py` makes the new table from a dump, offline, and refuses anything but the expected change.
`lab/repartition.py` writes it from TWRP after checking the dump, the disk and that nothing is mounted, reads it back, and
restores the old one if it differs. The numbers fit **this** tablet: read both files before you use them on another.
Android's data is erased. Enable USB debugging in the new Android before you count on `adb`.

Never touch `persist`, `fsg`, `modemst1/2`, `devinfo`, `frp` or `misc`: they hold what the maker wrote for this one tablet.
