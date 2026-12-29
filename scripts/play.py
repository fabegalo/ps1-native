"""Start the original console in a window, with or without a disc, preparing its code first when needed."""
import argparse, pathlib, subprocess, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import prepare as work
from prepare import EXE, PROGRAMS, ROOT, Prepared, compiler, disc_directory, firmware_id, grow, insert, modules, prepare, ready

# Half of the check is left alone. Then Start skips the opening and Circle leaves questions, to reach the title screen too.
CHECK = ['--frames', '5400', '--press', ','.join(f'{f}:start,{f+120}:circle' for f in range(3000, 5200, 240))]


def main():
    a = argparse.ArgumentParser(description=__doc__)
    a.add_argument('firmware', type=pathlib.Path); a.add_argument('--disc', type=pathlib.Path, help='CUE sheet to insert before power-on')
    a.add_argument('--build', type=pathlib.Path, default=PROGRAMS)
    a.add_argument('--prepare', action='store_true', help='prepare everything and leave without opening the window')
    a.add_argument('--launcher', action='store_true', help='print progress, and cancel a preparation when standard input closes')
    a.add_argument('session', nargs='*', help='session arguments after --')
    o = a.parse_args(); session, console = o.build/f'ps1-session{EXE}', o.build/f'ps1-console{EXE}'
    if not session.exists(): raise SystemExit(f'{session} not found. Build the project first; see README.md.')
    name = firmware_id(o.firmware); out = ROOT/'.local/prepared'/name; cards = ROOT/'.local/cards'; cards.mkdir(parents=True, exist_ok=True)
    what = 'console'
    if o.launcher: work.tell = lambda stage, done=0, total=0: print('@', what, stage, done, total, flush=True); work.cancel_with_input()
    if not ready(out):
        # Visits the menu, the memory card manager and the CD player once.
        visit = ['--frames', '1300', '--card1', str(out/'preparation.mcd'), '--press', '620:down,660:up,700:cross,1000:cross,1160:down,1200:cross']
        if code := prepare(o.firmware, console, out, visit, 40, 600, compiler(install=o.launcher)): return code
    what = 'game'; disc = o.disc and disc_directory(out, o.disc)
    if disc and not ready(disc):
        # All code comes from the disc. The run checks it, and adds what the game changes in the firmware's own code as it starts.
        if code := prepare(o.firmware, console, out, CHECK, 40, 600, compiler(install=o.launcher), o.disc): return code
    if o.prepare: return 0
    work.tell('play')
    snapshot = (disc or out)/'missing.ram'
    result = subprocess.run([str(session), '--bios', str(o.firmware), *modules(out, disc), *(insert(disc, o.disc, originals=True) if disc else []), '--snapshot', str(snapshot),
                             '--card1', str(cards/'card1.mcd'), '--card2', str(cards/'card2.mcd'), *o.session], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, text=True)
    print(result.stdout, end='')
    if result.returncode == 3:
        print('Preparing the missing code...', flush=True); base = store = Prepared(out, compiler(install=o.launcher))
        if disc: store = Prepared(disc, compiler(install=o.launcher), base)
        error = grow(store, o.firmware.read_bytes(), result.stdout, snapshot, base)
        print(error or 'Prepared. Start again to continue.')
    return result.returncode


if __name__ == '__main__':
    code = main()
    if '--launcher' in sys.argv: print('@ - exit', code, 0, flush=True)
    sys.exit(code)
