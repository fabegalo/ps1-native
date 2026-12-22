import hashlib, io, pathlib, sys, tarfile, tempfile, unittest
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]/'scripts'))
from toolchain import unpack


class Toolchain(unittest.TestCase):
    def test_verified_selection(self):
        with tempfile.TemporaryDirectory() as t:
            t = pathlib.Path(t); archive = t/'a.tar.xz'
            with tarfile.open(archive, 'w:xz') as tar:
                for name in ('llvm/bin/clang++.exe', 'llvm/bin/clang-tidy.exe', 'llvm/lib/clang/23/include/a.h', 'llvm/lib/clang/../../../escape'):
                    info = tarfile.TarInfo(name); info.size = 1; tar.addfile(info, io.BytesIO(b'x'))
            with self.assertRaises(ValueError): unpack(archive, '0'*64, t/'bad')
            self.assertEqual(sorted(p.name for p in t.iterdir()), ['a.tar.xz'])
            unpack(archive, hashlib.sha256(archive.read_bytes()).hexdigest(), t/'out')
            self.assertEqual(sorted(p.relative_to(t/'out').as_posix() for p in (t/'out').rglob('*') if p.is_file()), ['bin/clang++.exe', 'lib/clang/23/include/a.h'])


if __name__ == '__main__': unittest.main()
