"""Start the original console in a window, with or without a disc, preparing its code first when needed."""
import argparse, hashlib, pathlib, subprocess, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from prepare import ROOT, Prepared, compiler, disc_directory, grow, insert, modules, prepare, ready

EXE = '.exe' if sys.platform == 'win32' else ''


def main():
    a = argparse.ArgumentParser(description=__doc__)
    a.add_argument('firmware', type=pathlib.Path); a.add_argument('--disc', type=pathlib.Path, help='CUE sheet to insert before power-on')
    a.add_argument('--build', type=pathlib.Path, default=ROOT/'build')
    a.add_argument('--prepare', action='store_true', help='prepare everything and leave without opening the window')
    a.add_argument('session', nargs='*', help='session arguments after --')
    o = a.parse_args(); session, console = o.build/f'ps1-session{EXE}', o.build/f'ps1-console{EXE}'
    if not session.exists(): raise SystemExit(f'{session} not found. Build the project first; see README.md.')
    name = hashlib.sha256(o.firmware.read_bytes()).hexdigest()[:16]; out = ROOT/'.local/prepared'/name; cards = ROOT/'.local/cards'; cards.mkdir(parents=True, exist_ok=True)
    if not ready(out):
        # Visits the menu, the memory card manager and the CD player once.
        visit = ['--frames', '1300', '--card1', str(out/'preparation.mcd'), '--press', '620:down,660:up,700:cross,1000:cross,1160:down,1200:cross']
        if code := prepare(o.firmware, console, out, visit, 40, 600, compiler()): return code
    disc = o.disc and disc_directory(out, o.disc)
    if disc and not ready(disc):
        # All code comes from the disc. The run checks it, and adds what the game changes in the firmware's own code as it starts.
        if code := prepare(o.firmware, console, out, ['--frames', '3000'], 40, 600, compiler(), o.disc): return code
    if o.prepare: return 0
    snapshot = (disc or out)/'missing.ram'
    result = subprocess.run([str(session), '--bios', str(o.firmware), *modules(out, disc), *(insert(disc, o.disc) if disc else []), '--snapshot', str(snapshot),
                             '--card1', str(cards/'card1.mcd'), '--card2', str(cards/'card2.mcd'), *o.session], stdout=subprocess.PIPE, text=True)
    print(result.stdout, end='')
    if result.returncode == 3:
        print('Preparing the missing code...', flush=True); base = store = Prepared(out, compiler())
        if disc: store = Prepared(disc, compiler(), base)
        error = grow(store, o.firmware.read_bytes(), result.stdout, snapshot, base)
        print(error or 'Prepared. Start again to continue.')
    return result.returncode


if __name__ == '__main__': sys.exit(main())
