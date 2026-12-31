#!/usr/bin/env python3
"""Build the sound archive: the audio DSP start, the AudioReach graph and the AW88461 driver of UniXNU-tb710fu
(package/audio) with the two speakers, the bus and the DSP images of the tb321fu. From build-tb321fu-wifi.py."""
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
DEVICE = Path(os.environ['UNIXNU_DEVICE']).resolve() if os.environ.get('UNIXNU_DEVICE') else ROOT
PACKAGE = DEVICE / 'package/audio'
OUT = ROOT / 'build/tb321fu-audio'


def reported(path):
    for base in (DEVICE, ROOT):
        try:
            return str(path.relative_to(base))
        except ValueError:
            pass
    return str(path)


RECORD_C = ROOT / 'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/osfmk/DEVELOPMENT/startup.o.json'
RECORD_CPP = ROOT / 'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/iokit/DEVELOPMENT/IOPlatformExpert.cpo.json'
RECORD_BSD = ROOT / 'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/bsd/DEVELOPMENT/crc32.o.json'
C_SOURCES = [PACKAGE / name for name in (
    'QcomSmem.c', 'QcomSmp2p.c', 'QcomGlink.c', 'QcomQmp.c', 'QcomMdt.c', 'QcomRpmh.c',
    'Tb710fuAcf.c', 'Tb710fuGeniI2c.c', 'Tb710fuAw88461.c', 'Tb710fuGpr.c', 'Tb710fuAudioReach.c',
    'Tb710fuAudioGain.c', 'Tb710fuAudioEngine.c', 'Tb710fuMicHw.c')]
BSD_SOURCES = [PACKAGE / 'Tb710fuAdspFirmware.c', PACKAGE / 'Tb710fuAddon.c']
CPP_SOURCES = [PACKAGE / name for name in (
    'Tb710fuAdsp.cpp', 'Tb710fuAudio.cpp', 'Tb710fuAudioService.cpp', 'Sound.cpp',
    'Tb321fuFastRpc.cpp', 'Tb321fuSensors.cpp')]
HEADERS = sorted(PACKAGE.glob('*.h'))
# Bluetooth: UniXNU/QcaBluetooth (qca/) and the board driver of y700-gen3-macos; its firmware is in the add-on.
BLUETOOTH = DEVICE / 'package/bluetooth'
BSD_SOURCES += [BLUETOOTH / 'BtFirmware.c'] + [BLUETOOTH / 'qca' / name for name in (
    'qbt_core.c', 'qbt_linux.c', 'qbt_tty.c', 'btqca.c')]
CPP_SOURCES += [BLUETOOTH / 'Tb321fuBluetooth.cpp']
HEADERS += sorted(BLUETOOTH.rglob('*.h'))
# Brightness (KTZ8866), buttons and battery of y700-gen3-macos; the bus core is UniXNU-sheng's GeniI2c. The battery uses the audio DSP's link.
POWER = DEVICE / 'package/power'
BSD_SOURCES += [POWER / 'GeniI2c.c', POWER / 'Tb321fuExtras.c', POWER / 'Tb321fuIpiAuto.c']
CPP_SOURCES += [POWER / 'Tb321fuBacklight.cpp', POWER / 'Tb321fuBattery.cpp', POWER / 'Tb321fuSmc.cpp', POWER / 'Tb321fuButtons.cpp', POWER / 'Tb321fuSleep.cpp',
                POWER / 'Tb321fuCover.cpp']
HEADERS += sorted(POWER.glob('*.h'))
# The clocks of the memory, the shared cache and the cores.
C_SOURCES += [POWER / 'Tb321fuCoreTimes.c']
CPP_SOURCES += [POWER / name for name in ('Tb321fuClocks.cpp', 'Tb321fuMemory.cpp', 'Tb321fuNight.cpp', 'Tb321fuScreen.cpp', 'Tb321fuCpuFreq.cpp', 'Tb321fuSystemCache.cpp')]
HEADERS += [DEVICE / 'package/CpuSpeed.h']
# USB accessories: kern.tb321fu_usb
USB = DEVICE / 'package/usb'
CPP_SOURCES += [USB / 'Tb321fuUsbWake.cpp', USB / 'Tb321fuUsbHost.cpp', USB / 'Tb321fuUsb3.cpp']
HEADERS += sorted(USB.glob('*.h'))
SERVICES = ('Tb710fuAudioService.cpp', 'Tb321fuBattery.cpp', 'Tb321fuSmc.cpp', 'Tb321fuUsbHost.cpp')
TARGET = ''  # the triple of scripts/kernel_target.py, set in main


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def helper(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def compile_command(record, source, output, includes, extra):
    arguments = record['arguments']
    command = []
    index = 0
    replaced = False
    output_seen = False
    while index < len(arguments):
        value = arguments[index]
        if value == record['file']:
            if not replaced:
                command.append(str(source))
                replaced = True
        elif value == '-o':
            if not output_seen:
                command.extend(['-o', str(output)])
                output_seen = True
            index += 1
        elif value in ('-MF', '-MT', '-MQ', '-MJ'):
            index += 1
        elif value in ('-MD', '-MMD', '-MP'):
            pass
        elif value == '-Xclang' and index + 1 < len(arguments) and arguments[index + 1].startswith('-W'):
            index += 1
        elif value.startswith('-Wno-'):
            command.append(value)
        elif not value.startswith('-W'):
            command.append(value)
        index += 1
    if not replaced:
        raise SystemExit(f'{record["file"]}: compile record does not name its source')
    if not output_seen:
        command.extend(['-o', str(output)])
    command = ['--target=' + TARGET if value.startswith('--target=') else value for value in command]
    command += ['-Oz', '-Wall', '-Wextra', '-Werror', '-Wno-overriding-option', '-Wno-unused-parameter']
    for include in includes:
        command += ['-I', str(include)]
    command += extra
    return command


def defer_constructor(obj, late, init):
    data = bytearray(obj.read_bytes())
    count = struct.unpack_from('<I', data, 16)[0]
    symtab, renamed, offset = None, 0, 32
    for _ in range(count):
        command, size = struct.unpack_from('<II', data, offset)
        if command == 0x19:
            sections = struct.unpack_from('<I', data, offset + 64)[0]
            for index in range(sections):
                section = offset + 72 + index * 80
                if data[section:section + 16].rstrip(b'\0') == b'__mod_init_func':
                    data[section:section + 16] = b'__mod_deferred\0\0'
                    flags = struct.unpack_from('<I', data, section + 64)[0]
                    struct.pack_into('<I', data, section + 64, flags & ~0xff)
                    renamed += 1
        elif command == 0x2:
            symtab = struct.unpack_from('<IIII', data, offset + 8)
        offset += size
    if not renamed:
        raise SystemExit(f'{obj}: expected eager metaclass constructor section missing')
    symoff, nsyms, stroff, _ = symtab
    external = 0
    for index in range(nsyms):
        entry = symoff + index * 16
        string, n_type = struct.unpack_from('<IB', data, entry)
        name = bytes(data[stroff + string:]).split(b'\0', 1)[0]
        if name == init.encode():
            struct.pack_into('<B', data, entry + 4, n_type | 0x01)
            external += 1
    if not external:
        raise SystemExit(f'{obj}: expected deferred constructor {init} missing from symbols')
    late.write_bytes(bytes(data))


def invalidate_link(digest):
    records = ROOT / 'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837'
    target = records / 'mach.development.bcm2837.unstripped.noctf'
    stamp = records / '.tb321fu-audio-link-input.json'
    text = json.dumps({'archive_sha256': digest}, indent=2) + '\n'
    previous = stamp.read_text() if stamp.is_file() else ''
    if previous == text:
        return False
    target.unlink(missing_ok=True)
    with tempfile.NamedTemporaryFile(mode='w', dir=records, prefix=stamp.name + '.', delete=False) as stream:
        temporary = Path(stream.name)
        stream.write(text)
    os.replace(temporary, stamp)
    return True


def main():
    global TARGET
    device = Path(os.environ['UNIXNU_DEVICE']).resolve()
    tree = Path.cwd().resolve()
    catalog = tree / 'components.toml'
    if not catalog.is_symlink():
        raise SystemExit('Expected the fixed framework catalog link in the resolved tree')
    framework = catalog.resolve().parent
    revision = subprocess.check_output(['git', '-C', str(framework), 'rev-parse', 'HEAD'], text=True).strip()

    for record in (RECORD_C, RECORD_CPP, RECORD_BSD):
        if not record.is_file():
            raise SystemExit(f'{record} missing; build the minimal XNU kernel first')
    c_record = json.loads(RECORD_C.read_text().strip().rstrip(','))
    cpp_record = json.loads(RECORD_CPP.read_text().strip().rstrip(','))
    bsd_record = json.loads(RECORD_BSD.read_text().strip().rstrip(','))

    adapter = helper('tb321fu_audio_compile', framework / 'scripts/build-sheng-source-drivers.py')
    target = helper('tb321fu_audio_target', framework / 'scripts/kernel_target.py')

    TARGET = target.TRIPLE
    OUT.mkdir(parents=True, exist_ok=True)
    archive = OUT / 'libTb321fuAudio.a'
    archive.unlink(missing_ok=True)
    objects, commands = [], {}
    includes = [PACKAGE, DEVICE / '.cache/tb321fu-sensor-reg', BLUETOOTH, BLUETOOTH / 'qca', POWER]
    flags = [part for include in includes for part in ('-I', str(include))]

    for source in C_SOURCES + BSD_SOURCES:
        output = OUT / (source.stem + '.o')
        record = bsd_record if source in BSD_SOURCES else c_record
        command = compile_command(record, source, output, includes,
                                  ['-mgeneral-regs-only', '-Wno-implicit-fallthrough']
                                  + (['-Wno-error']
                                     if BLUETOOTH in source.parents else []))
        commands[source.name] = command
        result = subprocess.run(command, cwd=record['directory'], text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        (OUT / (source.stem + '.log')).write_text(result.stdout)
        if result.returncode:
            raise SystemExit(f'{source.name}:\nCMD: {" ".join(command)}\n'
                             f'RECORD: {record["arguments"]}\n{result.stdout[-6000:]}')
        target.check_object(output.read_bytes(), source.name)
        objects.append(output)

    for source in CPP_SOURCES:
        output = OUT / (source.stem + '.o')
        command = adapter.compile_command(cpp_record, source, output, flags, [])
        command = ['--target=' + TARGET if value.startswith('--target=') else value for value in command]
        command += ['-DXNU_TARGET_OS_OSX=1', '-Wno-unused-parameter', '-Wno-implicit-fallthrough',
                    '-Wno-missing-designated-field-initializers', '-Wno-sign-compare',
                    '-Wno-missing-field-initializers', '-Wno-unused-function']
        if BLUETOOTH in source.parents:
            command += ['-Wno-error', '-Os']
        commands[source.name] = command
        result = subprocess.run(command, cwd=cpp_record['directory'], text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        (OUT / (source.stem + '.log')).write_text(result.stdout)
        if result.returncode:
            raise SystemExit(f'{source.name}:\nCMD: {" ".join(command)}\n'
                             f'RECORD: {cpp_record["arguments"]}\n{result.stdout[-6000:]}')
        if source.name in SERVICES:
            late = OUT / (source.stem + '.late.o')
            defer_constructor(output, late, '__GLOBAL__sub_I_' + source.name)
            target.check_object(late.read_bytes(), late.name)
            objects.append(late)
        else:
            target.check_object(output.read_bytes(), source.name)
            objects.append(output)

    subprocess.run(['xcrun', 'ar', 'rcs', str(archive), *map(str, objects)], check=True)
    digest = sha(archive)
    report = {
        'archive': str(archive),
        'archive_sha256': digest,
        'framework_revision': revision,
        'objects': {obj.name: sha(obj) for obj in objects},
        'sources': {reported(path): sha(path) for path in C_SOURCES + BSD_SOURCES + CPP_SOURCES + HEADERS},
        'compile_commands_sha256': {name: hashlib.sha256(json.dumps(cmd).encode()).hexdigest()
                                    for name, cmd in commands.items()},
        'provenance': 'UniXNU-tb710fu package/Tb710fuAudio and Tb710fuAdsp; the bus set-up of UniXNU-houji',
    }
    (OUT / 'build-report.json').write_text(json.dumps(report, indent=2) + '\n')
    if invalidate_link(digest):
        print('tb321fu sound archive changed: invalidated the XNU link target')
    print(f'tb321fu sound archive passed: {archive} ({digest[:12]})')


if __name__ == '__main__':
    sys.exit(main())
