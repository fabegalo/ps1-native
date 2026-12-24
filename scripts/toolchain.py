"""Download the LLVM pinned in deps.lock.json into .local/toolchains, keeping only what this project uses."""
import hashlib, json, pathlib, platform, re, shutil, sys, tarfile, tempfile, urllib.request

ROOT = pathlib.Path(__file__).resolve().parents[1]
EXE = '.exe' if sys.platform == 'win32' else ''
WANTED = re.compile(r'(bin/(clang(\+\+)?|lld-link|llvm-(ar|lib|ranlib|rc|mt|cvtres|nm))\.exe|lib/clang/.+|LICENSE.*)$')
# Elsewhere it only prepares games, which takes the compiler, the linker and the compiler's own headers.
SMALL = re.compile(r'(bin/(clang-\d+|lld)|lib/clang/\d+/include/.+)$')


def target():
    arch = {'amd64': 'x64', 'x86_64': 'x64', 'arm64': 'arm64', 'aarch64': 'arm64'}[platform.machine().lower()]
    return {'win32': 'windows', 'darwin': 'macos'}.get(sys.platform, 'linux') + '-' + arch


def fetch(package, folder):
    """Download into folder and verify before anything reads it."""
    archive = pathlib.Path(folder)/'archive'; print('Downloading', package['url'], file=sys.stderr, flush=True)
    with urllib.request.urlopen(package['url'], timeout=60) as source, open(archive, 'wb') as f: shutil.copyfileobj(source, f, 1 << 20)
    verify(archive, package['sha256']); return archive


def verify(archive, sha256):
    with open(archive, 'rb') as f: found = hashlib.file_digest(f, 'sha256').hexdigest()
    if found != sha256: raise ValueError(f'SHA-256 mismatch: {found}')


def unpack(archive, sha256, out, wanted=WANTED):
    """Verify the whole archive before reading it, then extract the wanted files next to their final place."""
    verify(archive, sha256); out.parent.mkdir(parents=True, exist_ok=True); part = pathlib.Path(tempfile.mkdtemp(dir=out.parent))
    try:
        with tarfile.open(archive, 'r|*') as tar:
            for member in tar:
                name = member.name.partition('/')[2]
                if member.isfile() and wanted.match(name) and '..' not in name.split('/'):
                    if wanted is SMALL and name.startswith('bin/'): name = 'bin/ld.lld' if name == 'bin/lld' else 'bin/clang++'      # each acts by the name it is started with
                    path = part/name; path.parent.mkdir(parents=True, exist_ok=True)
                    with tar.extractfile(member) as source, open(path, 'wb') as f: shutil.copyfileobj(source, f, 1 << 20)
                    if member.mode & 0o111: path.chmod(0o755)
        if not any((part/'bin'/n).is_file() for n in ('clang++', 'clang++.exe')): raise ValueError('The archive has no clang++')
        part.chmod(0o755); part.rename(out)
    except BaseException:
        shutil.rmtree(part, ignore_errors=True); raise


def main():
    lock = json.loads((ROOT/'deps.lock.json').read_text())['llvm']; out = ROOT/f'.local/toolchains/llvm-{lock["version"]}'; package = lock.get(target())
    if not package: raise SystemExit(f'LLVM publishes no build for {target()}. Install clang from your system and set PS1_NATIVE_CLANG.')
    if not (out/f'bin/clang++{EXE}').exists():
        out.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=out.parent) as temporary:
            unpack(fetch(package, temporary), package['sha256'], out, WANTED if sys.platform == 'win32' else SMALL)
    print(out/f'bin/clang++{EXE}')


if __name__ == '__main__': main()
