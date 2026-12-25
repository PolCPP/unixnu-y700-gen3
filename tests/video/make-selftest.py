#!/usr/bin/env python3
"""Makes package/video/Tb321fuVideoClips.h: the small clips the driver decodes at level 4 and the sums their pictures must have.
H.264 and HEVC come from this Mac's own encoder (VideoToolbox), VP9 from libvpx, AV1 from SVT-AV1; the sums from ffmpeg's software decoders.
  make-selftest.py [--keep]    --keep: clips already in clips/selftest are used as they are"""
import hashlib, subprocess, sys
from pathlib import Path
HERE = Path(__file__).resolve().parents[1]
CLIPS, OUT = HERE / 'clips/selftest', HERE / 'package/video/Tb321fuVideoClips.h'
W, H, FRAMES = 416, 240, 20
SRC = ['-f', 'lavfi', '-i', f'testsrc2=size={W}x{H}:rate=24:duration=1', '-frames:v', str(FRAMES)]
VT = ['-bf', '2', '-g', '12']
# Two passes: only then does libvpx use hidden pictures, whose empty buffers the driver must pass over.
VP = ['-c:v', 'libvpx-vp9', '-b:v', '200k', '-g', '16', '-auto-alt-ref', '1', '-lag-in-frames', '16', '-arnr-maxframes', '5']
AV = ['-c:v', 'libsvtav1', '-preset', '6', '-crf', '45', '-g', '12']
SET = [  # name, fourcc of the driver, ten bits, codec mask, encoder, bitstream filter
    ('h264', 'H264', 0, 1, ['-vf', 'format=nv12', '-c:v', 'h264_videotoolbox', '-profile:v', 'high', *VT, '-b:v', '250k'], 'h264_mp4toannexb'),
    ('hevc', 'HEVC', 0, 2, ['-vf', 'format=nv12', '-c:v', 'hevc_videotoolbox', '-profile:v', 'main', *VT, '-b:v', '200k', '-tag:v', 'hvc1'], 'hevc_mp4toannexb'),
    ('hevc10', 'HEVC', 1, 2, ['-vf', 'format=p010le', '-c:v', 'hevc_videotoolbox', '-profile:v', 'main10', *VT, '-b:v', '200k', '-tag:v', 'hvc1'], 'hevc_mp4toannexb'),
    ('vp9', 'VP90', 0, 4, ['-vf', 'format=yuv420p', *VP], 'null'),
    ('av1', 'AV01', 0, 8, ['-vf', 'format=yuv420p', *AV], 'null'),
    ('av110', 'AV01', 1, 8, ['-vf', 'format=yuv420p10le', *AV], 'null'),
    ('vp910', 'VP90', 1, 4, ['-vf', 'format=yuv420p10le', *VP, '-profile:v', '2'], 'null'),
]

def ff(*args):
    return subprocess.run(['ffmpeg', '-hide_banner', '-loglevel', 'error', '-y', *args], check=True, stdout=subprocess.PIPE).stdout

def main():
    CLIPS.mkdir(parents=True, exist_ok=True)
    text = ['/* Made by tools/make-selftest.py: test pictures (testsrc2) drawn and encoded on this Mac. Do not edit. */',
            '#pragma once', '#include <stdint.h>',
            'struct Tb321fuVideoClip { const char *name; uint32_t fourcc, width, height, tenBit, codec, units, pictures;',
            '    const uint32_t *sizes; const uint8_t *bytes; const uint64_t *sums; };']
    table = []
    for name, fourcc, ten, mask, encoder, bsf in SET:
        path = CLIPS / f'{name}.mp4'
        if '--keep' not in sys.argv or not path.exists():
            if 'libvpx-vp9' in encoder:
                passes = ['-passlogfile', str(CLIPS / name)]
                ff(*SRC, *encoder, '-pass', '1', *passes, '-f', 'null', '/dev/null')
                ff(*SRC, *encoder, '-pass', '2', *passes, str(path))
                (CLIPS / f'{name}-0.log').unlink()
            else:
                ff(*SRC, *encoder, str(path))
        raw = ff('-i', str(path), '-c', 'copy', '-bsf:v', bsf, '-f', 'rawvideo', '-')
        lines = ff('-i', str(path), '-c', 'copy', '-bsf:v', bsf, '-f', 'framecrc', '-').decode().splitlines()
        sizes = [int(l.split(',')[4]) for l in lines if l and l[0] != '#']
        assert sum(sizes) == len(raw) and len(sizes) == FRAMES, (name, sum(sizes), len(raw), len(sizes))
        pictures = ff('-i', str(path), '-fps_mode', 'passthrough', '-pix_fmt', 'p010le' if ten else 'nv12', '-f', 'rawvideo', '-')
        size = W * H * 3 // 2 * (1 + ten)
        assert len(pictures) == size * FRAMES, name
        sums = [hashlib.sha256(pictures[i * size:(i + 1) * size]).digest()[:8] for i in range(FRAMES)]
        assert len(set(sums)) == FRAMES, name
        text.append(f'static const uint32_t k_{name}_sizes[] = {{{",".join(map(str, sizes))}}};')
        text.append(f'static const uint64_t k_{name}_sums[] = {{{",".join("0x%016xull" % int.from_bytes(s, "big") for s in sums)}}};')
        text.append(f'static const uint8_t k_{name}_bytes[] __attribute__((section("__TEXT_EXEC,__clips"))) = {{')   # the kernel's __TEXT and __DATA have no room
        text += \
            [','.join(map(str, raw[i:i + 48])) + ',' for i in range(0, len(raw), 48)]
        text.append('};')
        code = int.from_bytes(fourcc.encode(), 'little')
        table.append(f'    {{"{name}", {code:#x}u, {W}, {H}, {ten}, {mask}, {len(sizes)}, {FRAMES}, k_{name}_sizes, k_{name}_bytes, k_{name}_sums}},')
        print(f'{name}: {len(raw)} bytes, {len(sizes)} units')
    text += ['static const struct Tb321fuVideoClip kTb321fuVideoClips[] = {', *table, '};', '']
    OUT.write_text('\n'.join(text))
main()
