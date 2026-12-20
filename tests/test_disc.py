import contextlib
import io
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'scripts'))
import ps1


def both(value):
    return value.to_bytes(4, 'little') + value.to_bytes(4, 'big')


def record(name, sector, size, flags=0):
    row = bytearray((33 + len(name) + 1) & ~1)
    row[0] = len(row)
    row[2:10] = both(sector)
    row[10:18] = both(size)
    row[25] = flags
    row[32] = len(name)
    row[33:33+len(name)] = name
    return row


def image(cnf=b'BOOT = cdrom:\\TEST_000.01;1\r\n', sectors=22, pc=0x80010000):
    data = bytearray(22 * 2048)
    pvd = memoryview(data)[16*2048:17*2048]
    pvd[:7] = b'\x01CD001\x01'
    pvd[80:88] = both(sectors)
    pvd[128:132] = b'\x00\x08\x08\x00'
    pvd[156:190] = record(b'\0', 18, 2048, 2)
    entries = record(b'TEST_000.01;1' if cnf else b'PSX.EXE;1', 20, 4096)
    if cnf:
        entries += record(b'SYSTEM.CNF;1', 19, len(cnf))
        data[19*2048:19*2048+len(cnf)] = cnf
    data[18*2048:18*2048+len(entries)] = entries
    data[20*2048:20*2048+8] = b'PS-X EXE'
    struct.pack_into('<4I', data, 20*2048+16, pc, 0, 0x80010000, 2048)
    return data


class Disc(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)
        self.path = self.folder/'sample.iso'

    def test_boot_and_fallback(self):
        for cnf, expected in ((b'BOOT=cdrom:TEST_000.01;1', 'TEST_000.01'), (None, 'PSX.EXE')):
            data = image(cnf)
            self.path.write_bytes(data)
            result = ps1.inspect(self.path)
            self.assertEqual(result['boot'], expected)
            self.assertEqual(result['entry'], '0x80010000')
            self.assertEqual(self.path.read_bytes(), data)

    def test_split_audio_and_raw_mode2(self):
        data = image(sectors=23)
        raw = self.folder/'data.bin'
        with raw.open('wb') as f:
            for i in range(0,len(data),2048):
                f.write(ps1.SYNC + bytes(3) + b'\2' + bytes(8) + data[i:i+2048] + bytes(280))
        audio = self.folder/'track2.bin'
        audio.write_bytes(bytes(2352))
        cue = self.folder/'sample.cue'
        cue.write_text('FILE "data.bin" BINARY\n TRACK 01 MODE2/2352\n INDEX 01 00:00:00\n'
                       'FILE "track2.bin" BINARY\n TRACK 02 AUDIO\n INDEX 01 00:00:00\n')
        self.assertEqual(ps1.inspect(cue)['audio_tracks'], 1)
        with raw.open('r+b') as f:
            f.seek(18*2352+24+2)
            f.write(both(21))
        with self.assertRaisesRegex(ValueError, 'extent'):
            ps1.inspect(cue)

    def test_reject_invalid(self):
        swapped = image()
        swapped[16*2048+87] ^= 1
        for bad in (image(b'BOOT2 = cdrom0:\\PS2;1'), image(pc=0x80020000),
                    image(sectors=99), image()[:-1], swapped):
            self.path.write_bytes(bad)
            with self.assertRaises(ValueError):
                ps1.inspect(self.path)
        cue = self.folder/'bad.cue'
        cue.write_text('FILE "../outside.bin" BINARY\n TRACK 01 MODE2/2352\n INDEX 01 00:00:00\n')
        with self.assertRaisesRegex(ValueError, 'adjacent'):
            ps1.inspect(cue)

    def test_scan(self):
        games = self.folder/'games'/'one'
        games.mkdir(parents=True)
        (games/'valid.iso').write_bytes(image())
        (games/'bad.iso').write_bytes(b'bad')
        with patch.object(ps1, 'ROOT', self.folder), patch.object(sys, 'argv', ['ps1.py', 'scan']), \
                contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(ps1.main(), 1)
        records = json.loads((self.folder/'.local/catalog.json').read_text())
        self.assertEqual(len(records['entries']), 1)
        self.assertTrue((self.folder/'bios').is_dir())


if __name__ == '__main__':
    unittest.main()
