"""Prepare original console code as a native module: find all of it in the firmware and on the discs, compile it, then run cold to check."""
import argparse, concurrent.futures as cf, hashlib, json, os, pathlib, shutil, subprocess, sys, time
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from discover import discover
from programs import RAM, embedded, programs
from r3000 import Image, cut, emit
from tracks import disc_set, tracks, write

ROOT = pathlib.Path(__file__).resolve().parents[1]
RUNTIME = ROOT/'src/runtime'
SUFFIX = {'win32': '.dll', 'darwin': '.dylib'}.get(sys.platform, '.so')
FLAGS = ['-std=c++20', '-O2', '-fno-strict-aliasing', '-fvisibility=hidden', '-w'] + ([] if sys.platform == 'win32' else ['-fPIC'])
CHUNK = 1000
ROM = 0x1fc00000
FORMAT = 2                              # blocks at physical addresses
WORKERS = max(1, min(10, (os.cpu_count() or 2) - 4))
KERNEL = 0x10000                        # RAM kept by the firmware; what games change there is much the same in all of them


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
        saved = json.loads((directory/'blocks.json').read_text()) if (directory/'blocks.json').exists() else {}
        self.scan = saved.get('scan')
        if saved.get('format') == FORMAT:
            self.groups = [[(pc, tuple(w)) for pc, w in g] for g in saved['groups']]
            self.known |= {b for g in self.groups for b in g}
            if saved['key'] != self.key or not self.module.exists(): self.build(range(len(self.groups)))

    def run(self, *args): subprocess.run([str(a) for a in (self.clang, *args)], check=True)

    def add(self, blocks):
        fresh = sorted(set(blocks) - self.known)
        if not fresh and self.module.exists(): return 0
        first = len(self.groups)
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
        with cf.ThreadPoolExecutor(WORKERS) as pool: list(pool.map(compile_, which))
        n = len(self.groups); names = range(n); table = self.dir/'table.cpp'
        export = '__declspec(dllexport)' if sys.platform == 'win32' else '__attribute__((visibility("default")))'
        table.write_text('#include "guest.h"\n' + ''.join(f'extern const Block g{i}[];' for i in names) +
            f'\nstatic const Block*const groups[]={{{",".join(f"g{i}" for i in names)}}};static const u32 sizes[]={{{",".join(str(len(g)) for g in self.groups)}}};\n'
            f'extern "C" {export} const Module ps1_module;extern "C" const Module ps1_module={{ModuleAbi,sizeof(Core),groups,sizes,{n}}};\n')
        self.run(*FLAGS, '-I', RUNTIME, '-shared', table, *(self.dir/f'g{i}.o' for i in names),
                 *(['-fuse-ld=lld'] if sys.platform != 'darwin' else []), '-o', self.module)
        self.save()

    def save(self): (self.dir/'blocks.json').write_text(json.dumps(dict(format=FORMAT, key=self.key, scan=self.scan, groups=self.groups), separators=(',', ':')))


def scan_key():
    """Changes when a better search could find more."""
    return hashlib.sha256(b''.join((ROOT/'scripts'/n).read_bytes() for n in ('discover.py', 'programs.py', 'r3000.py'))).hexdigest()


def blocks_of(program): return discover(Image(program.base, program.data[:max(0, RAM-program.base)]), [program.entry] if program.entry else [], set())


def scan(store, found):
    """Add every block of these programs. Code whose address is unknown is reported, never skipped silently."""
    found = {(p.base, p.data): p for p in found}.values(); lost = [p for p in found if p.base is None]; found = [p for p in found if p.base is not None]
    with cf.ProcessPoolExecutor(max(1, WORKERS//2)) as pool: blocks = set().union(*pool.map(blocks_of, found))
    store.scan = scan_key(); count = store.add(blocks); store.save()
    print(f'{len(found)} programs, {count} new blocks', flush=True)
    for p in lost: print(f'code at an unknown address: {p.name} +{p.offset:x}, {len(p.data)} bytes', flush=True)


def ready(directory):
    """Whether a finished preparation is still current."""
    return (directory/'ready').exists() and (directory/'ready').read_text() == scan_key() and (directory/f'module{SUFFIX}').exists()


def grow(store, rom, report, snapshot, firmware_store=None):
    """Add the block a run reported as missing, with everything reachable from it. Returns an error or None."""
    pc = int(report.split('missing ')[1].split()[0], 16) & 0x1fffffff
    if pc < KERNEL and firmware_store: store = firmware_store
    image = Image(0, snapshot.read_bytes()[:KERNEL if pc < KERNEL else RAM]) if pc < RAM else Image(ROM, rom)
    got = cut(image, pc)
    if not got: return f'no valid code at {pc:08x}'
    block = pc, tuple(got[0])
    if block in store.known: return f'block {pc:08x} is present but does not match'
    store.add(discover(image, [pc], store.known) | {block})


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
    if store.scan != scan_key():
        store.add(discover(Image(ROM, rom), [ROM, ROM+0x180], store.known)); scan(store, embedded('firmware', rom))
    if disc:
        out = disc_directory(out, disc); store = Prepared(out, clang, firmware_store); arguments = [*insert(out, disc), *arguments]; snapshot = out/'missing.ram'
        if store.scan != scan_key(): scan(store, (p for cue in disc_set(disc) for p in programs(cue)))
    for turn in range(rounds):
        result = subprocess.run([str(console), '--bios', str(firmware), *modules(firmware_store.dir, disc and out), '--snapshot', str(snapshot), *arguments], capture_output=True, text=True, timeout=110)
        print(f'{time.time()-began:6.1f}s {result.stdout.strip()} {result.stderr.strip()}', flush=True)
        if result.returncode != 3:
            if not result.returncode: (out/'ready').write_text(scan_key())
            return result.returncode
        if time.time() - began > budget: print('time budget reached; run again to continue'); return 3
        if error := grow(store, rom, result.stdout, snapshot, firmware_store): print(error); return 4
    return 3


def main():
    a = argparse.ArgumentParser(description=__doc__)
    a.add_argument('firmware', type=pathlib.Path); a.add_argument('--console', type=pathlib.Path, default=ROOT/'build'/('ps1-console' + ('.exe' if sys.platform == 'win32' else '')))
    a.add_argument('--disc', type=pathlib.Path, help='CUE sheet'); a.add_argument('--rounds', type=int, default=40); a.add_argument('--budget', type=float, default=85); a.add_argument('arguments', nargs='*', help='console arguments after --')
    o = a.parse_args(); name = hashlib.sha256(o.firmware.read_bytes()).hexdigest()[:16]
    sys.exit(prepare(o.firmware, o.console, ROOT/'.local/prepared'/name, o.arguments, o.rounds, o.budget, compiler(), o.disc))


if __name__ == '__main__': main()
