#!/usr/bin/env python3
"""Build the TB321FU CoreAudio HAL speaker plugin (hal/Tb321fuAudioPlugIn.c) for macOS arm64e.

Usage:
  build-tb321fu-audio-hal.py OUTDIR [TARGET]
Writes OUTDIR/Tb321fuAudio.driver and OUTDIR/trust.json (executable CDHash).
"""
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
if len(sys.argv) not in (2, 3):
    sys.exit(__doc__)
out = Path(sys.argv[1]).resolve()
target = sys.argv[2] if len(sys.argv) == 3 else "arm64e-apple-macos15.0"

mac_sdk = subprocess.check_output(["xcrun", "--sdk", "macosx", "--show-sdk-path"], text=True).strip()
bundle = out / "Tb321fuAudio.driver"
shutil.rmtree(bundle, ignore_errors=True)
contents = bundle / "Contents"
macos_dir = contents / "MacOS"
macos_dir.mkdir(parents=True)
executable = macos_dir / "Tb321fuAudio"

subprocess.run([
    "xcrun", "clang",
    "-target", target,
    "-isysroot", mac_sdk,
    "-I", str(ROOT / "package" / "audio"),
    "-O2", "-g0", "-Wall", "-Wextra", "-Werror",
    "-bundle", "-fvisibility=hidden",
    "-framework", "CoreFoundation",
    "-framework", "IOKit",
    str(ROOT / "hal" / "Tb321fuAudioPlugIn.c"),
    "-o", str(executable),
], check=True)

shutil.copyfile(ROOT / "hal" / "Info.plist", contents / "Info.plist")
subprocess.run(["codesign", "--force", "--sign", "-", str(bundle)], check=True)
info = subprocess.check_output(["codesign", "-dvvv", str(executable)], stderr=subprocess.STDOUT, text=True)
m = re.search(r"CDHash=([0-9a-fA-F]{40})", info)
if not m:
    raise RuntimeError(f"Could not extract CDHash from codesign output:\n{info}")
cdhash = m.group(1).lower()
(out / "trust.json").write_text(json.dumps({"cdhash": cdhash, "bundle": "Tb321fuAudio.driver"}, indent=2) + "\n")
print(f"Built {bundle} cdhash={cdhash}")
