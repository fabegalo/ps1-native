import hashlib, io, pathlib, sys, tarfile, tempfile, unittest
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]/'scripts'))
from toolchain import unpack
import bootstrap_cmake as cmake


class Toolchain(unittest.TestCase):
    def test_cmake_rejects_bad_archive_offline(self):
        with tempfile.TemporaryDirectory() as folder:
            cache = pathlib.Path(folder)
            archive = cache/f'cmake-{cmake.VERSION}-{cmake.host_asset()}'
            archive.write_bytes(b'corrupt download')
            with self.assertRaisesRegex(RuntimeError, 'SHA-256 mismatch'):
                cmake.ensure_cmake(cache)
            self.assertEqual(list(cache.iterdir()), [archive])

    def test_package_requires_pinned_build(self):
        from package import build_cache
        with tempfile.TemporaryDirectory() as folder:
            build = pathlib.Path(folder)
            cache = build/'CMakeCache.txt'
            for version in ('3.31.12', cmake.VERSION):
                cache.write_text(''.join(f'CMAKE_CACHE_{part}_VERSION:INTERNAL={value}\n'
                                         for part, value in zip(('MAJOR', 'MINOR', 'PATCH'), version.split('.'))))
                if version == cmake.VERSION:
                    self.assertEqual(build_cache(build)['CMAKE_CACHE_MAJOR_VERSION'], version.split('.')[0])
                else:
                    with self.assertRaisesRegex(ValueError, 'Expected CMake'):
                        build_cache(build)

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
