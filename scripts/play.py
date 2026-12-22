"""Start the original console menu in a window, preparing the firmware first when needed."""
import argparse, hashlib, pathlib, subprocess, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from prepare import ROOT, SUFFIX, Prepared, compiler, grow, prepare

EXE = '.exe' if sys.platform == 'win32' else ''


def main():
    a = argparse.ArgumentParser(description=__doc__)
    a.add_argument('firmware', type=pathlib.Path); a.add_argument('--build', type=pathlib.Path, default=ROOT/'build')
    a.add_argument('session', nargs='*', help='session arguments after --')
    o = a.parse_args(); session, console = o.build/f'ps1-session{EXE}', o.build/f'ps1-console{EXE}'
    if not session.exists(): raise SystemExit(f'{session} not found. Build the project first; see README.md.')
    name = hashlib.sha256(o.firmware.read_bytes()).hexdigest()[:16]; out = ROOT/'.local/prepared'/name; cards = ROOT/'.local/cards'; cards.mkdir(parents=True, exist_ok=True)
    if not (out/f'module{SUFFIX}').exists():
        # Visits the menu, the memory card manager and the CD player once.
        visit = ['--frames', '1300', '--card1', str(out/'preparation.mcd'), '--press', '620:down,660:up,700:cross,1000:cross,1160:down,1200:cross']
        if code := prepare(o.firmware, console, out, visit, 40, 600, compiler()): return code
    snapshot = out/'missing.ram'
    result = subprocess.run([str(session), '--bios', str(o.firmware), '--module', str(out/f'module{SUFFIX}'), '--snapshot', str(snapshot),
                             '--card1', str(cards/'card1.mcd'), '--card2', str(cards/'card2.mcd'), *o.session], stdout=subprocess.PIPE, text=True)
    print(result.stdout, end='')
    if result.returncode == 3:
        print('Preparing the missing code...', flush=True); error = grow(Prepared(out, compiler()), o.firmware.read_bytes(), result.stdout, snapshot)
        print(error or 'Prepared. Start again to continue.')
    return result.returncode


if __name__ == '__main__': sys.exit(main())
