"""Prepare original console code as a native module: discover, compile, run cold, add what was missing, repeat."""
import argparse, concurrent.futures as cf, hashlib, json, os, pathlib, shutil, subprocess, sys, time
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from discover import discover
from r3000 import Image, cut, emit
from tracks import disc_set, tracks, write

ROOT = pathlib.Path(__file__).resolve().parents[1]
RUNTIME = ROOT/'src/runtime'
SUFFIX = {'win32': '.dll', 'darwin': '.dylib'}.get(sys.platform, '.so')
FLAGS = ['-std=c++20', '-O2', '-fno-strict-aliasing', '-fvisibility=hidden', '-w'] + ([] if sys.platform == 'win32' else ['-fPIC'])
CHUNK = 1000


def compiler():
    """An explicit PS1_NATIVE_CLANG wins; otherwise the pinned LLVM from this checkout or PATH."""
    exe = 'clang++' + ('.exe' if sys.platform == 'win32' else '')
    lock = json.loads((ROOT/'deps.lock.json').read_text())['llvm']['version']
    if chosen := os.environ.get('PS1_NATIVE_CLANG'): return pathlib.Path(chosen)
    for c in (ROOT/f'.local/toolchains/llvm-{lock}/bin'/exe, shutil.which('clang++')):
        if c and pathlib.Path(c).is_file():
            found = subprocess.run([str(c), '--version'], capture_output=True, text=True, check=True).stdout
            if f'version {lock}' in found: return pathlib.Path(c)
    raise SystemExit(f'LLVM {lock} not found. Set PS1_NATIVE_CLANG to its clang++.')


class Prepared:
    """Blocks of one firmware or disc, their objects and the linked module."""
    def __init__(self, directory, clang, base=None):
        self.dir, self.clang = directory, clang
        self.groups, self.known = [], set(base.known) if base else set()     # blocks of the base module are not repeated
        directory.mkdir(parents=True, exist_ok=True)
        inputs = [RUNTIME/'guest.h', ROOT/'scripts/r3000.py']
        self.key = hashlib.sha256(b''.join(p.read_bytes() for p in inputs) + ' '.join(FLAGS).encode()).hexdigest()
        self.module = directory/f'module{SUFFIX}'
        if (directory/'blocks.json').exists():
            saved = json.loads((directory/'blocks.json').read_text())
            self.groups = [[(pc, tuple(w)) for pc, w in g] for g in saved['groups']]
            self.known |= {b for g in self.groups for b in g}
            if saved['key'] != self.key or not self.module.exists(): self.build(range(len(self.groups)))

    def run(self, *args): subprocess.run([str(a) for a in (self.clang, *args)], check=True)

    def add(self, blocks):
        fresh = sorted(set(blocks) - self.known); first = len(self.groups)
        self.known |= set(fresh)
        self.groups += [fresh[i:i+CHUNK] for i in range(0, len(fresh), CHUNK)]
        self.build(range(first, len(self.groups)))
        return len(fresh)

    def build(self, which):
        def compile_(g):
            source = ['#include "guest.h"\n']; table = []
            for i, (pc, words) in enumerate(self.groups[g]):
                source += [emit(pc, words, f'b{i}'), f'static const u32 w{i}[]={{{",".join(map(hex, words))}}};\n']
                table.append(f'{{0x{pc:08x}u,{len(words)},w{i},b{i}}}')
            source.append(f'extern const Block g{g}[];const Block g{g}[]={{{",".join(table)}}};\n')
            path = self.dir/f'g{g}.cpp'; path.write_text(''.join(source))
            self.run(*FLAGS, '-I', RUNTIME, '-c', path, '-o', path.with_suffix('.o')); path.unlink()
        with cf.ThreadPoolExecutor(max(1, min(6, (os.cpu_count() or 2) - 2))) as pool: list(pool.map(compile_, which))
        n = len(self.groups); names = range(n); table = self.dir/'table.cpp'
        export = '__declspec(dllexport)' if sys.platform == 'win32' else '__attribute__((visibility("default")))'
        table.write_text('#include "guest.h"\n' + ''.join(f'extern const Block g{i}[];' for i in names) +
            f'\nstatic const Block*const groups[]={{{",".join(f"g{i}" for i in names)}}};static const u32 sizes[]={{{",".join(str(len(g)) for g in self.groups)}}};\n'
            f'extern "C" {export} const Module ps1_module;extern "C" const Module ps1_module={{ModuleAbi,sizeof(Core),groups,sizes,{n}}};\n')
        self.run(*FLAGS, '-I', RUNTIME, '-shared', table, *(self.dir/f'g{i}.o' for i in names),
                 *(['-fuse-ld=lld'] if sys.platform != 'darwin' else []), '-o', self.module)
        (self.dir/'blocks.json').write_text(json.dumps(dict(key=self.key, groups=self.groups), separators=(',', ':')))


def grow(store, rom, report, snapshot):
    """Add the block a run reported as missing, with everything reachable from it. Returns an error or None."""
    pc = int(report.split('missing ')[1].split()[0], 16)
    image = Image(pc & 0xe0000000, snapshot.read_bytes()) if pc & 0x1fffffff < 0x200000 else Image(0xbfc00000, rom)
    got = cut(image, pc)
    if not got: return f'no valid code at {pc:08x}'
    block = pc, tuple(got[0])
    if block in store.known: return f'block {pc:08x} is present but does not match'
    store.add(discover(image, [pc], store.known)[1] | {block})


def disc_directory(firmware_directory, disc):
    """A game is prepared per firmware, because the firmware decides what is loaded around it. Its discs share one module, named after the first."""
    with open(tracks(disc_set(disc)[0])[0][4], 'rb') as f: return firmware_directory/('disc-' + hashlib.sha256(f.read(1 << 24)).hexdigest()[:16])


def insert(directory, disc):
    """Describe every disc of the game for the runtime, with the chosen one inside."""
    cues = disc_set(disc); arguments = []
    for n, cue in enumerate(cues, 1):
        suffix = str(n) if n > 1 else ''; write(cue, directory/f'tracks{suffix}.txt'); arguments += [f'--disc{suffix}', str(directory/f'tracks{suffix}.txt')]
    return [*arguments, '--tray', str(cues.index(pathlib.Path(disc).resolve())+1)]


def modules(firmware_directory, disc_directory_=None):
    found = ['--module', str(firmware_directory/f'module{SUFFIX}')]
    if disc_directory_:
        if (disc_directory_/f'module{SUFFIX}').exists(): found += ['--game', str(disc_directory_/f'module{SUFFIX}')]
    return found


def prepare(firmware, console, out, arguments, rounds, budget, clang, disc=None):
    rom = firmware.read_bytes()
    if len(rom) != 0x80000: raise SystemExit('Expected a 512 KiB PlayStation firmware image')
    began = time.time(); firmware_store = store = Prepared(out, clang); snapshot = out/'missing.ram'
    if not store.groups: print('firmware blocks', store.add(discover(Image(0xbfc00000, rom), [0xbfc00000, 0xbfc00180], set())[1]), flush=True)
    if disc:
        out = disc_directory(out, disc); store = Prepared(out, clang, firmware_store); arguments = [*insert(out, disc), *arguments]; snapshot = out/'missing.ram'
    for turn in range(rounds):
        result = subprocess.run([str(console), '--bios', str(firmware), *modules(firmware_store.dir, disc and out), '--snapshot', str(snapshot), *arguments], capture_output=True, text=True, timeout=110)
        print(f'{time.time()-began:6.1f}s {result.stdout.strip()} {result.stderr.strip()}', flush=True)
        if result.returncode != 3: return result.returncode
        if time.time() - began > budget: print('time budget reached; run again to continue'); return 3
        if error := grow(store, rom, result.stdout, snapshot): print(error); return 4
    return 3


def main():
    a = argparse.ArgumentParser(description=__doc__)
    a.add_argument('firmware', type=pathlib.Path); a.add_argument('--console', type=pathlib.Path, default=ROOT/'build'/('ps1-console' + ('.exe' if sys.platform == 'win32' else '')))
    a.add_argument('--disc', type=pathlib.Path, help='CUE sheet'); a.add_argument('--rounds', type=int, default=40); a.add_argument('--budget', type=float, default=85); a.add_argument('arguments', nargs='*', help='console arguments after --')
    o = a.parse_args(); name = hashlib.sha256(o.firmware.read_bytes()).hexdigest()[:16]
    sys.exit(prepare(o.firmware, o.console, ROOT/'.local/prepared'/name, o.arguments, o.rounds, o.budget, compiler(), o.disc))


if __name__ == '__main__': main()
