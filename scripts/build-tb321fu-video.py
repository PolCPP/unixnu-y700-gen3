#!/usr/bin/env python3
"""Build the video archive: the Iris (VPU 3.3) decoder of UniXNU-tb710fu with the tb321fu's levels. From build-tb321fu-audio.py.

  build-tb321fu-video.py                    in the resolved kernel tree, as the other add-on archives
  build-tb321fu-video.py --check OUT PKG    compile only: sources from PKG, everything written to OUT, the link target untouched
"""
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = Path(__file__).resolve().parents[1]
CHECK = len(sys.argv) == 4 and sys.argv[1] == '--check'
if CHECK:
    ROOT = Path.cwd().resolve()
DEVICE = Path(os.environ['UNIXNU_DEVICE']).resolve() if os.environ.get('UNIXNU_DEVICE') else ROOT
PACKAGE = Path(sys.argv[3]).resolve() if CHECK else DEVICE / 'package/video'
OUT = Path(sys.argv[2]).resolve() if CHECK else ROOT / 'build/tb321fu-video'
CAMERA = PACKAGE.parent / 'camera'    # the camera bench shares the decoder's memory translation
AUDIO = DEVICE / 'package/audio'      # QcomMdt, QcomRpmh, QcomScm: only their headers, the code is in the sound archive
OBJ = ROOT / 'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837'
RECORD_C = OBJ / 'osfmk/DEVELOPMENT/startup.o.json'
RECORD_CPP = OBJ / 'iokit/DEVELOPMENT/IOPlatformExpert.cpo.json'
RECORD_BSD = OBJ / 'bsd/DEVELOPMENT/crc32.o.json'
IRIS = PACKAGE / 'iris'
C_SOURCES = [PACKAGE / 'Sm8550AppsSmmu.c', PACKAGE / 'PadIrisClock.c', *sorted((IRIS / 'src').glob('*.c')),
             PACKAGE / 'linux-iris/iris_vpu_buffer.c']
BSD_SOURCES = [PACKAGE / 'Tb321fuVideoFile.c', CAMERA / 'Tb321fuCameraNode.c']
CPP_SOURCES = [CAMERA / 'Tb321fuCamera.cpp', PACKAGE / 'Tb321fuVideo.cpp', PACKAGE / 'Tb321fuVideoTest.cpp', IRIS / 'kernel/IrisMedia.cpp',
               IRIS / 'kernel/VtHost.cpp', IRIS / 'kernel/VtParavirt.cpp', IRIS / 'kernel/AvdProvider.cpp']
SERVICES = ('VtParavirt.cpp', 'AvdProvider.cpp')    # classes of IOKit: their constructor is run late, when the driver asks


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def helper(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def run(source, command, directory):
    result = subprocess.run(command, cwd=directory, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    (OUT / (source.stem + '.log')).write_text(result.stdout)
    if result.returncode:
        raise SystemExit(f'{source.name}:\n{result.stdout[-6000:]}')


def main():
    catalog = ROOT / 'components.toml'
    if not catalog.is_symlink():
        raise SystemExit('Expected the fixed framework catalog link in the resolved tree')
    framework = catalog.resolve().parent
    for record in (RECORD_C, RECORD_CPP, RECORD_BSD):
        if not record.is_file():
            raise SystemExit(f'{record} missing; build the minimal XNU kernel first')
    c_record, cpp_record, bsd_record = (json.loads(r.read_text().strip().rstrip(',')) for r in (RECORD_C, RECORD_CPP, RECORD_BSD))
    adapter = helper('tb321fu_video_compile', framework / 'scripts/build-sheng-source-drivers.py')
    target = helper('tb321fu_video_target', framework / 'scripts/kernel_target.py')
    audio = helper('tb321fu_video_audio', DEVICE / 'scripts/build-tb321fu-audio.py')   # compile_command and defer_constructor
    audio.TARGET = target.TRIPLE

    OUT.mkdir(parents=True, exist_ok=True)
    archive = OUT / 'libTb321fuVideo.a'
    archive.unlink(missing_ok=True)
    includes = [IRIS / 'include', IRIS / 'src', IRIS / 'kernel', IRIS / 'shim', PACKAGE / 'linux-iris', PACKAGE, CAMERA, AUDIO,
                framework / 'kits/ArmSmmu4K']
    flags = [part for include in includes for part in ('-I', str(include))]
    commands = {}

    def one(source):
        output = OUT / (source.stem + '.o')
        if source.suffix == '.c':
            record = bsd_record if source in BSD_SOURCES else c_record
            command = audio.compile_command(record, source, output, includes,
                                            ['-mgeneral-regs-only', '-Wno-implicit-fallthrough', '-Wno-sign-compare',
                                             '-Wno-missing-field-initializers', '-Wno-unused-function']
                                            + ([] if source.parent in (PACKAGE, CAMERA) else ['-Wno-error']))
        else:
            record = cpp_record
            command = adapter.compile_command(record, source, output, flags, [])
            command = ['--target=' + target.TRIPLE if value.startswith('--target=') else value for value in command]
            command += ['-DXNU_TARGET_OS_OSX=1', '-Os', '-Wno-unused-parameter', '-Wno-implicit-fallthrough',
                        '-Wno-missing-designated-field-initializers', '-Wno-missing-field-initializers', '-Wno-sign-compare',
                        '-Wno-unused-function', '-Wno-deprecated-declarations']
        commands[source.name] = command
        run(source, command, record['directory'])
        if source.name in SERVICES:
            late = OUT / (source.stem + '.late.o')
            audio.defer_constructor(output, late, '__GLOBAL__sub_I_' + source.name)
            output = late
        target.check_object(output.read_bytes(), output.name)
        return output

    with ThreadPoolExecutor(2) as pool:
        objects = list(pool.map(one, C_SOURCES + BSD_SOURCES + CPP_SOURCES))
    subprocess.run(['xcrun', 'ar', 'rcs', str(archive), *map(str, objects)], check=True)
    digest = sha(archive)
    (OUT / 'build-report.json').write_text(json.dumps({
        'archive_sha256': digest,
        'objects': {obj.name: sha(obj) for obj in objects},
        'sources': {str(p.relative_to(PACKAGE.parent)): sha(p) for d in (PACKAGE, CAMERA) for p in sorted(d.rglob('*')) if p.is_file()},
        'compile_commands_sha256': {n: hashlib.sha256(json.dumps(c).encode()).hexdigest() for n, c in sorted(commands.items())},
        'provenance': 'UniXNU-tb710fu package/Tb710fuIris with patches/iris33 applied; see package/video/UPSTREAM'}, indent=2) + '\n')
    if not CHECK:
        invalidate_link(digest)
    print(f'tb321fu video archive passed: {archive} ({digest[:12]})')


def invalidate_link(digest):
    stamp = OBJ / '.tb321fu-video-link-input.json'
    text = json.dumps({'archive_sha256': digest}, indent=2) + '\n'
    if stamp.is_file() and stamp.read_text() == text:
        return
    (OBJ / 'mach.development.bcm2837.unstripped.noctf').unlink(missing_ok=True)
    with tempfile.NamedTemporaryFile(mode='w', dir=OBJ, prefix=stamp.name + '.', delete=False) as stream:
        stream.write(text)
    os.replace(stream.name, stamp)
    print('tb321fu video archive changed: invalidated the XNU link target')


if __name__ == '__main__':
    sys.exit(main())
