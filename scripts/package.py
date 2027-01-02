"""Pack a finished build into one archive that runs after extracting it. It holds no firmware, game or save, and publishes nothing.

Windows and Linux packages carry the pinned compiler, so a preparation needs nothing installed. macOS uses Apple's."""
import argparse, json, os, pathlib, re, shutil, sys, tarfile, tempfile, zipfile
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from prepare import EXE, ROOT, compiler
from toolchain import fetch, target

SCRIPTS = ('discover', 'library', 'play', 'prepare', 'programs', 'ps1', 'r3000', 'tracks')
PYTHON_UNUSED = {'test', 'idlelib', 'tkinter', 'turtledemo', 'turtle.py', 'ensurepip', 'site-packages', '__pycache__'}
WINDOWS_PYTHON = re.compile(r'(python(w?\.exe|3\d*\.dll|\d+\.(zip|_pth))|vcruntime140(_1)?\.dll|(_bz2|_ctypes|_lzma|_multiprocessing|_overlapped|_queue|_socket|select|unicodedata)\.pyd|libffi-8\.dll|LICENSE\.txt)$')
HERE = {'bios': 'Put your console\'s original BIOS here: a 512 KiB file.\nColoque aqui a BIOS original do seu console: um arquivo de 512 KiB.\n',
        'games': 'Put each game here in its own folder, with its CUE sheet and all BIN files.\nColoque aqui cada jogo em sua pasta, com a folha CUE e todos os arquivos BIN.\n'}


def copy(source, to): to.parent.mkdir(parents=True, exist_ok=True); shutil.copy2(source, to)


def python(out):
    package = json.loads((ROOT/'deps.lock.json').read_text())['python'][target()]; tools = out/'tools/python'
    with tempfile.TemporaryDirectory() as folder:
        archive = fetch(package, folder)
        if sys.platform == 'win32':
            with zipfile.ZipFile(archive) as z:
                for name in z.namelist():
                    if WINDOWS_PYTHON.match(name): z.extract(name, tools)
            licence = tools/'LICENSE.txt'
        else:
            with tarfile.open(archive) as tar:
                for m in tar:
                    parts = pathlib.PurePosixPath(m.name).parts[1:]; program = parts[:1] == ('bin',) and re.fullmatch(r'python3(\.\d+)?', parts[-1]); library = len(parts) > 2 and parts[0] == 'lib' and re.fullmatch(r'python3\.\d+', parts[1])
                    if not (m.isfile() or m.issym()) or '..' in parts or not (program or library and not (PYTHON_UNUSED & set(parts[2:]) or parts[2].startswith('config-') or '_tkinter' in parts[-1]) or len(parts) == 2 and parts[0] == 'lib' and parts[1].startswith('libpython')): continue
                    path = tools.joinpath(*parts); path.parent.mkdir(parents=True, exist_ok=True)
                    if m.issym(): path.symlink_to(m.linkname)
                    else: path.write_bytes(tar.extractfile(m).read()); path.chmod(0o755 if m.mode & 0o111 else 0o644)
            licence = next((tools/'lib').glob('python3.*/LICENSE.txt'))
        copy(licence, out/'licenses/python.txt')


def llvm(out):
    clang = compiler(); version = json.loads((ROOT/'deps.lock.json').read_text())['llvm']['version']; tools = out/'tools/llvm'
    linker = 'lld-link.exe' if EXE else 'ld.lld'; headers = clang.parent.parent/'lib/clang'/version.split('.')[0]/'include'
    copy(clang, tools/'bin'/clang.name); copy(clang.parent/linker, tools/'bin'/linker)
    for pattern in ('stdint.h', 'stddef.h', 'limits.h', '__stddef_*.h'):      # all that guest.h reads
        for h in headers.glob(pattern): copy(h, tools/'lib/clang'/version.split('.')[0]/'include'/h.name)


def build_cache(build):
    cache = dict(re.findall(r'^(\w+):\w+=(.*)$', (build/'CMakeCache.txt').read_text(errors='replace'), re.M))
    version = '.'.join(cache.get(f'CMAKE_CACHE_{part}_VERSION', '') for part in ('MAJOR', 'MINOR', 'PATCH'))
    pinned = json.loads((ROOT/'deps.lock.json').read_bytes())['cmake']['version']
    if version != pinned:
        raise ValueError(f'Expected CMake {pinned}, found {version}. Rebuild with scripts/bootstrap_cmake.py.')
    return cache


def stage(build, out, version):
    cache = build_cache(build)
    copy(build/f'ps1-launcher{EXE}', out/f'ps1-native{EXE}')
    for name in ('ps1-session', 'ps1-console'): copy(build/f'{name}{EXE}', out/'bin'/f'{name}{EXE}')
    for f in (build/'fonts').glob('*.otf'): copy(f, out/'fonts'/f.name)
    for name in SCRIPTS: copy(ROOT/f'scripts/{name}.py', out/f'scripts/{name}.py')
    for name in ('src/runtime/guest.h', 'deps.lock.json', 'README.md', 'docs/assets/ps1-native-banner.png', 'docs/assets/driver-2.png', 'LICENSE', 'THIRD_PARTY_NOTICES.md', 'licenses/noto-ofl.txt'): copy(ROOT/name, out/name)
    copy(pathlib.Path(cache['SDL3_SOURCE_DIR'])/'LICENSE.txt', out/'licenses/sdl3.txt')
    imgui = cache.get('FETCHCONTENT_SOURCE_DIR_IMGUI') or build/'_deps/imgui-src'; copy(pathlib.Path(imgui)/'LICENSE.txt', out/'licenses/imgui.txt')
    if cache.get('PS1_ACHIEVEMENTS') == 'ON':
        for name in ('native_achievements', 'rcheevos'): copy(build/f'licenses/{name}.txt', out/f'licenses/{name}.txt')
    for folder, text in HERE.items(): (out/folder).mkdir(); (out/folder/'README.txt').write_text(text, encoding='utf-8')
    (out/'VERSION').write_text(version + '\n'); python(out)
    if sys.platform != 'darwin': llvm(out); copy(ROOT/'licenses/llvm.txt', out/'licenses/llvm.txt')


def pack(folder):
    """The dates are fixed, so nothing looks newer than the reader's clock."""
    files = sorted(p for p in folder.rglob('*') if p.is_file() or p.is_symlink())
    if sys.platform == 'win32':
        archive = folder.with_name(folder.name + '.zip')
        with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
            for p in files: i = zipfile.ZipInfo(p.relative_to(folder.parent).as_posix(), (2026, 1, 1, 0, 0, 0)); i.compress_type = zipfile.ZIP_DEFLATED; z.writestr(i, p.read_bytes())
        return archive
    archive = folder.with_name(folder.name + '.tar.gz')
    def plain(m): m.uid = m.gid = 0; m.uname = m.gname = ''; m.mtime = 1767225600; return m
    with tarfile.open(archive, 'w:gz') as tar:
        for p in files: tar.add(p, p.relative_to(folder.parent).as_posix(), filter=plain)
    return archive


def main():
    a = argparse.ArgumentParser(description=__doc__); a.add_argument('version'); a.add_argument('--build', type=pathlib.Path, default=ROOT/'build'); a.add_argument('--out', type=pathlib.Path, default=ROOT/'build/package'); o = a.parse_args()
    if not re.fullmatch(r'\d+\.\d+\.\d+(-(alpha|beta|rc)\.\d+)?', o.version): a.error('version looks like 0.1.0 or 0.1.0-alpha.1')
    folder = o.out.resolve()/f'ps1-native-{o.version}-{target()}'
    if folder.exists(): shutil.rmtree(folder)
    stage(o.build.resolve(), folder, o.version); archive = pack(folder); print(archive, f'{archive.stat().st_size/1e6:.0f} MB')


if __name__ == '__main__': main()
