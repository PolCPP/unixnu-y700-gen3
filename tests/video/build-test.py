#!/usr/bin/env python3
"""Compiles tools/tb321fu-video-test.m: build/test/mac/tb321fu-video-test for this Mac, and build/test/tablet/tb321fu-video-test, an arm64e
program with 4 KiB pages signed ad hoc, whose code hash (printed) must be in the tablet's trust cache.   build-test.py"""
import re, subprocess
from pathlib import Path
HERE = Path(__file__).resolve().parents[1]
sdk = subprocess.run(['xcrun', '--sdk', 'macosx', '--show-sdk-path'], check=True, capture_output=True, text=True).stdout.strip()
for kind, target, pages in (('mac', 'arm64-apple-macos14.0', []), ('tablet', 'arm64e-apple-macos14.0', ['-Wl,-segalign,0x1000'])):
    out = HERE / 'build/test' / kind / 'tb321fu-video-test'
    out.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(['xcrun', 'clang', '-target', target, '-isysroot', sdk, '-O2', '-Wall', '-Wextra', '-Werror', '-fobjc-arc', '-fblocks', *pages,
                    str(HERE / 'tools/tb321fu-video-test.m'), '-o', str(out), *(w for n in ('Foundation', 'AVFoundation', 'CoreMedia', 'CoreVideo',
                    'VideoToolbox', 'IOKit') for w in ('-framework', n))], check=True)
    if kind == 'tablet':
        subprocess.run(['codesign', '--force', '--sign', '-', '--pagesize', '4096', '--identifier', 'org.unixnu.tb321fu.video-test', str(out)],
                       check=True, capture_output=True)
        about = subprocess.run(['codesign', '-dvvv', str(out)], capture_output=True, text=True).stderr
        print(re.search(r'^CDHash=(\w+)', about, re.M)[1])
