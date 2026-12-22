"""Download the LLVM pinned in deps.lock.json into .local/toolchains, keeping only what this project uses."""
import hashlib, json, pathlib, re, shutil, sys, tarfile, tempfile, urllib.request

ROOT = pathlib.Path(__file__).resolve().parents[1]
WANTED = re.compile(r'(bin/(clang(\+\+)?|lld-link|llvm-(ar|lib|ranlib|rc|mt|cvtres|nm))\.exe|lib/clang/.+|LICENSE.*)$')


def unpack(archive, sha256, out):
    """Verify the whole archive before reading it, then extract the wanted files next to their final place."""
    with open(archive, 'rb') as f: found = hashlib.file_digest(f, 'sha256').hexdigest()
    if found != sha256: raise ValueError(f'SHA-256 mismatch: {found}')
    out.parent.mkdir(parents=True, exist_ok=True); part = pathlib.Path(tempfile.mkdtemp(dir=out.parent))
    try:
        with tarfile.open(archive, 'r|*') as tar:
            for member in tar:
                name = member.name.partition('/')[2]
                if member.isfile() and WANTED.match(name) and '..' not in name.split('/'):
                    target = part/name; target.parent.mkdir(parents=True, exist_ok=True)
                    with tar.extractfile(member) as source, open(target, 'wb') as f: shutil.copyfileobj(source, f, 1 << 20)
        if not (part/'bin/clang++.exe').is_file(): raise ValueError('The archive has no clang++')
        part.rename(out)
    except BaseException:
        shutil.rmtree(part, ignore_errors=True); raise


def main():
    lock = json.loads((ROOT/'deps.lock.json').read_text())['llvm']; out = ROOT/f'.local/toolchains/llvm-{lock["version"]}'
    if sys.platform != 'win32': raise SystemExit(f'Install LLVM {lock["version"]} from your system or llvm.org and set PS1_NATIVE_CLANG.')
    if not (out/'bin/clang++.exe').exists():
        package = lock['windows-x64']; out.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=out.parent) as temporary:
            archive = pathlib.Path(temporary)/'llvm.tar.xz'; print('Downloading', package['url'], flush=True)
            with urllib.request.urlopen(package['url'], timeout=60) as source, open(archive, 'wb') as f: shutil.copyfileobj(source, f, 1 << 20)
            print('Unpacking', flush=True); unpack(archive, package['sha256'], out)
    print(out/'bin/clang++.exe')


if __name__ == '__main__': main()
