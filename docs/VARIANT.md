<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
<!-- Sources: docs/STORAGE.md, docs/llm/hardware.md and the TB321FU_PRC report linked below. -->

# Identify an existing TB321FU layout offline

Use [the inventory check](../scripts/check-tb321fu-ufs-layout.py) before choosing a build. It works on saved files with Python 3.11+.
A match does not make the 12/256 build usable on 16/512. Never change a pin just to make a check pass.
There is no device connection or write mode. Exit codes and output may still change. **Every result has `install_allowed: false`.** Keep the input files private.

Use one tablet and one firmware version. Supply the actual model string and the independently recorded size of `sda` **in bytes**.
The four files are the binary Android `/memory…/reg` property (two big-endian address cells and two size cells per record),
the stock `006.dtb` extracted from `vendor_boot_a`, and a matched pair of captures from the first six and last five 4096-byte
blocks of `sda`. Only 32 entries of 128 bytes are recognized. A DTB from a download alone cannot tell you the memory size.
Use the live Android RAM map, not the memory node of `006.dtb`. Do not copy the capacity from another tablet.

If you saved `live.fdt`, you can make the local input like this. Lenovo's node is called `/memory`, in the live tree as in the stock `006.dtb`, where it is still empty:
the bootloader fills it in. `fdtget` also finds a single node with an address in its name under `/memory`, such as `/memory@80000000` in our own `dts/tb321fu.dts`.
On our live tree `fdtget -l` lists `memory` and then ends with an error; reading the property works. Use a new file in your private capture directory.

```sh
python3 - "$capture" <<'PY'
import subprocess, sys
from pathlib import Path
folder = Path(sys.argv[1])
cells = subprocess.check_output(['fdtget', '-t', 'bx', folder / 'live.fdt', '/memory', 'reg'])
data = bytes(int(x, 16) for x in cells.split())
if not data or len(data) % 16:
    sys.exit('invalid reg')
with (folder / 'memory.reg').open('xb') as output:
    output.write(data)
PY
```

With the four saved files and the two recorded values, run

```sh
python3 scripts/check-tb321fu-ufs-layout.py --model "$model" --disk-bytes "$bytes" \
  --memory-reg "$capture/memory.reg" --dtb "$capture/006.dtb" \
  --primary "$capture/sda-gpt-primary.bin" --backup "$capture/sda-gpt-backup.bin"
```

| Exit | Result | Meaning |
|---|---|---|
| 0 | `inventory-only` | Recognized 12/256 or 16/512 geometry with `userdata` reaching the end. Its space belongs to Android. |
| 3 | `stop-existing` | A known `unixnu` partition is already present. Preserve it and stop. |
| 2 | `stop` | An input failed validation or the combination is unknown. Check the original records and stop. |

A caller must also stop if the process fails or there is no JSON. Never chain a writer to this command.
The output excludes serials, GUIDs, paths, raw data and arbitrary partition names.

For exit 2, `unsupported model` refers to the recorded model string. `unrecognized firmware DTB` means the file matches neither reference.
A firmware update, a damaged copy or another DTB of `vendor_boot_a` can cause this. `known firmware DTB, unverified with this RAM and disk` means
the file matches the other reference. In either case check that it is the stock `006.dtb` from the same tablet and build. Keep the original pins.
The second answer can also come with the right file: a [12/256 port for CN .184](https://github.com/8gkgcom/y700-gen3-macos-boe/blob/c68e31b807886913c604b6d1a537e38e3b927fe5/01-board-touch.patch#L14)
names the same DTB as the 16/512 sample. We have no saved files of such a tablet, so the check stops there.

The [16/512 sample](https://github.com/Nothing1024/y700-gen3-macos/issues/16#issuecomment-8255065556) covers CN .184
before and after one 150 GiB split on the same tablet. For 12/256 the [earlier split](../lab/split.py) and the [later extension](STORAGE.md)
both mean stop. On 2026-12-31 the check was run on saved files of one 12/256 tablet with ZUI .136: its table as delivered gave 0,
the table after each of the two splits gave 3. The partitions before `userdata` are the same as in the .184 sample. The tests themselves use synthetic tables.
Other layouts, including 1 TB, stop. The script compares the upper RAM runs, selected DTB and GPT geometry only.
It cannot verify file provenance, the entire firmware, the low memory map, partition contents, free space or bootability.

For developers, run `python3 scripts/test-tb321fu-ufs-layout.py`. Its fixtures contain synthetic tables and no firmware.
