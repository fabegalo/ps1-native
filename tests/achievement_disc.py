"""Verify the original CUE path and rcheevos's PlayStation identifier independently."""
import hashlib
import pathlib
import subprocess
import sys
import tempfile
from test_disc import image, ps1
from prepare import insert


def main(test):
    with tempfile.TemporaryDirectory() as tmp:
        root = pathlib.Path(tmp)
        data = image()
        track = root / 'test.bin'
        with track.open('wb') as f:
            for lba in range(len(data) // 2048):
                f.write(ps1.SYNC + bytes((0, 2, (lba // 10) * 16 + lba % 10, 2)) + bytes(8))
                f.write(data[lba*2048:(lba+1)*2048] + bytes(280))
        first, second = (root / f'Test (Disc {n}).cue' for n in (1, 2))
        for cue in (first, second):
            cue.write_text('FILE "test.bin" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n')
        assert '--cue' not in insert(root, first)
        args = iter(insert(root, second, originals=True))
        options = dict(zip(args, args))
        assert options['--tray'] == '2' and options['--cue'] == str(first.resolve()) and options['--cue2'] == str(second.resolve())
        expected = hashlib.md5(b'TEST_000.01' + data[20*2048:]).hexdigest()
        subprocess.run([test, options['--cue2'], expected], check=True)
        subprocess.run([test, root / 'absent.cue', ''], check=True)


if __name__ == '__main__': main(sys.argv[1])
