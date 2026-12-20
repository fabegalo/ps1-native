"""Read an original PlayStation disc without mounting or extracting it."""
import argparse
from dataclasses import dataclass
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SECTOR = 2048
RAM = 2 * 1024 * 1024
SYNC = b'\0' + b'\xff' * 10 + b'\0'


@dataclass(frozen=True)
class Media:
    image: Path
    mode: str
    first: int = 0
    audio: int = 0
    audio_sectors: int = 0


def data_track(source):
    if source.suffix.lower() == '.iso':
        return Media(source, 'MODE1/2048')
    if source.suffix.lower() != '.cue':
        raise ValueError('Choose a CUE sheet or a 2048-byte sector ISO')
    if source.stat().st_size > 1024 * 1024:
        raise ValueError('Oversized CUE sheet')
    file = mode = first = data = None
    tracks = 0
    separate_audio = set()
    for line in source.read_text(encoding='utf-8-sig').splitlines():
        line = line.strip()
        if not line:
            continue
        cmd = line.split()[0].upper()
        if cmd == 'FILE':
            match = re.fullmatch(r'FILE\s+("[^"]+"|\S+)\s+BINARY', line, re.I)
            if not match:
                raise ValueError('Only BINARY files are supported')
            name = match[1].strip('"')
            if any(c in name for c in '/\\:') or name in ('.', '..'):
                raise ValueError('CUE files must name adjacent tracks')
            file = (source.parent / name).resolve(strict=True)
            if file.parent != source.parent or not file.is_file():
                raise ValueError('Invalid track location')
            mode = None
        elif cmd == 'TRACK':
            match = re.fullmatch(r'TRACK\s+(\d{1,2})\s+(\S+)', line, re.I)
            if not match or file is None or int(match[1]) != tracks + 1:
                raise ValueError('Invalid CUE track sequence')
            tracks += 1
            mode = match[2].upper()
            if tracks == 1:
                if mode not in ('MODE1/2048', 'MODE1/2352', 'MODE2/2352'):
                    raise ValueError('Unsupported PS1 data track')
                data = (file, mode)
            elif mode != 'AUDIO':
                raise ValueError('Multiple data tracks are unsupported')
            elif file != data[0]:
                if file.stat().st_size % 2352:
                    raise ValueError('Truncated audio track')
                separate_audio.add(file)
        elif cmd == 'INDEX' and tracks == 1:
            match = re.fullmatch(r'INDEX\s+01\s+(\d+):([0-5]\d):([0-7]\d)', line, re.I)
            if match:
                if first is not None or mode is None or int(match[3]) >= 75:
                    raise ValueError('Invalid or duplicate first index')
                first = (int(match[1])*60 + int(match[2]))*75 + int(match[3])
    if not data or first is None:
        raise ValueError('Missing first data track or INDEX 01')
    return Media(*data, first, tracks - 1, sum(p.stat().st_size // 2352 for p in separate_audio))


def both(data, offset):
    little, big = struct.unpack_from('<I', data, offset)[0], struct.unpack_from('>I', data, offset+4)[0]
    if little != big:
        raise ValueError('Inconsistent ISO 9660 byte order')
    return little


class Volume:
    def __init__(self, media, stream):
        self.media = media
        self.stream = stream
        self.stride = int(media.mode.split('/')[1])
        length = os.fstat(stream.fileno()).st_size
        self.limit = length // self.stride - media.first
        if length % self.stride or self.limit <= 16:
            raise ValueError('Truncated track')
        descriptor = self.sector(16)
        if descriptor[:7] != b'\x01CD001\x01' or descriptor[128:132] != b'\x00\x08\x08\x00':
            raise ValueError('Missing ISO 9660 primary volume descriptor')
        sectors = both(descriptor, 80)
        # A mixed-mode PVD may count all tracks. File reads must still
        # stay inside the first track, even with split BIN files.
        if not 16 < sectors <= self.limit + media.audio_sectors:
            raise ValueError('Invalid volume size')
        self.limit = min(sectors, self.limit)
        self.root = self.extent(descriptor[156:190], True)

    def sector(self, index):
        if index < 0 or index >= self.limit:
            raise ValueError('Sector outside volume')
        self.stream.seek((index+self.media.first)*self.stride)
        data = self.stream.read(self.stride)
        if len(data) != self.stride:
            raise ValueError('Truncated sector')
        if self.stride == SECTOR:
            return data
        if data[:12] != SYNC or data[15] != int(self.media.mode[4]):
            raise ValueError('Invalid raw sector header')
        if data[15] == 1:
            return data[16:16+SECTOR]
        if data[16:20] != data[20:24] or data[18] & 0x20:
            raise ValueError('Expected Mode 2 Form 1 data')
        return data[24:24+SECTOR]

    def extent(self, row, directory):
        if len(row) < 34 or row[0] != len(row) or row[32] > len(row)-33:
            raise ValueError('Invalid directory record')
        if row[1] or row[25] & 0x80 or bool(row[25] & 2) != directory or row[26:28] != b'\0\0':
            raise ValueError('Unsupported directory layout')
        block, size = both(row, 2), both(row, 10)
        if not size or block + (size+SECTOR-1)//SECTOR > self.limit:
            raise ValueError('Invalid file extent')
        return block, size

    def read(self, extent, cap):
        block, size = extent
        if size > cap:
            raise ValueError('File exceeds inspection limit')
        return b''.join(self.sector(block+i) for i in range((size+SECTOR-1)//SECTOR))[:size]

    def find(self, name):
        parts = name.upper().replace('\\', '/').strip('/').split('/')
        if len(parts) > 8 or any(not p or p in ('.', '..') for p in parts):
            raise ValueError('Invalid boot path')
        directory = self.root
        for depth, part in enumerate(parts):
            content = self.read(directory, 512*1024)
            pos, found = 0, None
            while pos < len(content):
                length = content[pos]
                if not length:
                    pos += SECTOR - pos % SECTOR
                    continue
                if length < 34 or pos % SECTOR + length > SECTOR or pos+length > len(content):
                    raise ValueError('Malformed directory record')
                row = content[pos:pos+length]
                pos += length
                label = row[33:33+row[32]].partition(b';')[0].upper()
                if label == part.encode('ascii'):
                    if found:
                        raise ValueError('Ambiguous boot file')
                    found = self.extent(row, depth < len(parts)-1)
            if not found:
                return None
            directory = found
        return directory


def inspect(source):
    source = Path(source).resolve(strict=True)
    media = data_track(source)
    with media.image.open('rb') as stream:
        volume = Volume(media, stream)
        config = volume.find('SYSTEM.CNF')
        name = 'PSX.EXE'
        if config:
            cnf = volume.read(config, 65536).decode('ascii', errors='replace')
            boot = re.findall(r'^\s*BOOT\s*=\s*cdrom:[\\/]*([^;\s]+)', cnf, re.I | re.M)
            if len(boot) != 1 or re.search(r'^\s*BOOT2\s*=', cnf, re.I | re.M):
                raise ValueError('Expected a PlayStation BOOT line in SYSTEM.CNF')
            name = boot[0]
        exe = volume.find(name)
        if not exe:
            raise ValueError('Boot executable not found')
        program = volume.read(exe, RAM+SECTOR)
    if len(program) < SECTOR or program[:8] != b'PS-X EXE':
        raise ValueError('Invalid PS-X EXE header')
    pc, gp, address, size = struct.unpack_from('<4I', program, 16)
    if size == 0 or size % SECTOR or size+SECTOR > len(program):
        raise ValueError('Invalid PS-X EXE payload size')
    def ram_offset(value):
        if value >> 29 not in (0, 4, 5) or value & 3 or (value & 0x1fffffff) >= RAM:
            raise ValueError('Unsupported RAM address')
        return value & 0x1fffffff
    start = ram_offset(address)
    if start+size > RAM or not start <= ram_offset(pc) < start+size:
        raise ValueError('Boot entry or load range outside executable RAM')
    return dict(format='ps1-disc-v1', source=str(source), track=str(media.image),
                sector_mode=media.mode, audio_tracks=media.audio, boot=name,
                entry=f'0x{pc:08x}', load=f'0x{address:08x}', gp=f'0x{gp:08x}', bytes=size,
                executable_sha256=hashlib.sha256(program[:SECTOR+size]).hexdigest())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['inspect', 'scan'])
    parser.add_argument('disc', nargs='?', type=Path)
    args = parser.parse_args()
    if (args.action == 'inspect') != bool(args.disc):
        parser.error('Use inspect <disc.cue|disc.iso> or scan')
    if args.disc:
        print(json.dumps(inspect(args.disc), indent=2))
        return 0
    folder = ROOT/'games'
    folder.mkdir(exist_ok=True)
    (ROOT/'bios').mkdir(exist_ok=True)
    entries, errors = [], 0
    for item in sorted(folder.rglob('*')):
        if item.suffix.lower() not in ('.cue', '.iso') or not item.is_file():
            continue
        try:
            if not item.resolve(strict=True).is_relative_to(folder.resolve()):
                raise ValueError('Disc outside games directory')
            entries.append(inspect(item))
        except (OSError, ValueError) as error:
            errors += 1
            print(f'{item.name}: {error}', file=sys.stderr)
    destination = ROOT/'.local'/'catalog.json'
    destination.parent.mkdir(exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=destination.parent, mode='w', encoding='utf-8', delete=False) as out:
        json.dump(dict(schema=1, entries=entries), out, indent=2)
    try:
        os.replace(out.name, destination)
    finally:
        Path(out.name).unlink(missing_ok=True)
    print(f'{len(entries)} discs identified, {errors} rejected')
    return int(bool(errors))


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, ValueError) as error:
        sys.exit(str(error))
