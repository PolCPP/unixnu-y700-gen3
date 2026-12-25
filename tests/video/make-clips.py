#!/usr/bin/env python3
"""Makes the clips of the VideoToolbox test: movies in clips/movies (H.264 and HEVC from this Mac's own encoder, VP9 and AV1 from libvpx
and SVT-AV1), and from each a .clip in clips/test: samples, codec record and the SHA-256 of every picture as ffmpeg's software decoders give
it. A movie that is there is kept.   make-clips.py"""
import hashlib, plistlib, struct, subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
HERE = Path(__file__).resolve().parents[1]
MOVIES, OUT = HERE / 'clips/movies', HERE / 'clips/test'
VP = ['-c:v', 'libvpx-vp9', '-g', '30', '-auto-alt-ref', '1', '-lag-in-frames', '16', '-row-mt', '1', '-cpu-used', '4']
SVT = ['-c:v', 'libsvtav1', '-preset', '8', '-crf', '40', '-g', '30']
def vt(kind, profile, *more): return ['-c:v', f'{kind}_videotoolbox', '-profile:v', profile, '-bf', '2', '-g', '30', *more]
SET = [  # name, size, pictures, ten bits, encoder
    ('1-h264-720p', '1280x720', 60, 0, vt('h264', 'high', '-b:v', '2M')),
    ('2-hevc-1080p', '1920x1080', 60, 0, vt('hevc', 'main', '-b:v', '3M', '-tag:v', 'hvc1')),
    ('3-hevc10-1080p', '1920x1080', 60, 1, vt('hevc', 'main10', '-b:v', '3M', '-tag:v', 'hvc1')),
    ('4-hevc10-2160p', '3840x2160', 60, 1, vt('hevc', 'main10', '-b:v', '6M', '-tag:v', 'hvc1')),
    ('5-vp9-1080p', '1920x1080', 60, 0, [*VP, '-b:v', '2M']),
    ('6-vp910-720p', '1280x720', 60, 1, [*VP, '-b:v', '1M', '-profile:v', '2']),
    ('7-av1-1080p', '1920x1080', 60, 0, SVT),
    ('8-av110-720p', '1280x720', 60, 1, SVT),
]
RECORDS = {b'avcC': 'avc1', b'hvcC': 'hvc1', b'vpcC': 'vp09', b'av1C': 'av01'}

def ff(*args, tool='ffmpeg'):
    quiet = ['-nostdin', '-hide_banner', '-loglevel', 'error', '-y'] if tool == 'ffmpeg' else ['-v', 'error']
    return subprocess.run([tool, *quiet, *args], check=True, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL).stdout

def one(job):
    name, size, count, ten, encoder = job
    width, height = map(int, size.split('x'))
    movie = MOVIES / f'{name}.mp4'
    if not movie.exists():
        source = ['-f', 'lavfi', '-i', f'testsrc2=size={size}:rate=30', '-frames:v', str(count), '-vf',
                  'noise=alls=6:allf=t,format=' + ('p010le' if 'videotoolbox' in encoder[1] else 'yuv420p10le') if ten else
                  'noise=alls=6:allf=t,format=' + ('nv12' if 'videotoolbox' in encoder[1] else 'yuv420p'), '-color_range', 'tv']
        if 'libvpx-vp9' in encoder:   # two passes, for hidden pictures
            log = ['-passlogfile', str(MOVIES / name)]
            ff(*source, *encoder, '-pass', '1', *log, '-f', 'null', '/dev/null')
            ff(*source, *encoder, '-pass', '2', *log, str(movie))
            (MOVIES / f'{name}-0.log').unlink()
        else: ff(*source, *encoder, str(movie))
    data = movie.read_bytes()
    kind = next(k for k in RECORDS if data.find(k) > 0)
    at = data.find(kind)
    record = data[at + 4:at - 4 + struct.unpack('>I', data[at - 4:at])[0]]
    rows = [l.split(',') for l in ff('-show_entries', 'packet=pts,size,pos,flags', '-of', 'csv=p=0', str(movie), tool='ffprobe').decode().split()]
    assert len(rows) == count, (name, len(rows))
    shown = sorted(int(r[0]) for r in rows)
    pictures = [data[int(r[2]):int(r[2]) + int(r[1])] for r in rows]
    keys = [r[3].startswith('K') for r in rows]
    places = [shown.index(int(r[0])) for r in rows]
    one_picture = width * height * 3 // 2 * (1 + ten)
    out = subprocess.Popen(['ffmpeg', '-nostdin', '-v', 'error', '-i', str(movie), '-fps_mode', 'passthrough', '-pix_fmt',
                            'p010le' if ten else 'nv12', '-f', 'rawvideo', '-'], stdout=subprocess.PIPE)
    sums = [hashlib.sha256(out.stdout.read(one_picture)).digest() for _ in range(count)]
    assert not out.stdout.read(1) and not out.wait() and len(set(sums)) == count, name
    (OUT / f'{name}.clip').write_bytes(plistlib.dumps({'codec': RECORDS[kind], 'atom': kind.decode(), 'config': record, 'width': width, 'height': height,
        'pictures': pictures, 'keys': keys, 'places': places, 'sums': [sums[p] for p in places], 'deep': bool(ten), 'full': False}, fmt=plistlib.FMT_BINARY))
    return f'{name}: {sum(map(len, pictures)) // 1024} KB, {count} pictures, {sum(keys)} key'

MOVIES.mkdir(parents=True, exist_ok=True); OUT.mkdir(parents=True, exist_ok=True)
with ThreadPoolExecutor(3) as pool:
    for line in pool.map(one, SET): print(line, flush=True)
