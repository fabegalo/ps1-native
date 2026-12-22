"""List the console's content for the launcher, one item per line with tab-separated fields: firmware, games, memory cards and what is prepared."""
import argparse, os, pathlib, re, sys, unicodedata
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from prepare import ROOT, compiler, disc_id, firmware_id, ready
from ps1 import inspect
from tracks import disc_set, tracks

LIST = ROOT/'.local/library.txt'        # content kept elsewhere: one path per line, never copied
CARDS = ROOT/'.local/cards'
REGIONS = {'U': 'NTSC-U', 'E': 'PAL', 'P': 'NTSC-J', 'J': 'NTSC-J', 'A': 'NTSC-U'}


def added(): return [pathlib.Path(p) for p in LIST.read_text(encoding='utf-8').splitlines() if p] if LIST.exists() else []


def files(folder, *suffixes): return sorted(p for p in folder.rglob('*') if p.suffix.lower() in suffixes and p.is_file()) if folder.is_dir() else []


def firmware(path):
    """Version and region of an original firmware image, or None for any other file."""
    if path.stat().st_size != 0x80000: return None
    rom = path.read_bytes()
    if b'Sony Computer Entertainment' not in rom: return None
    # The first consoles were sold only in Japan: 1.0 states no version and 1.1 no region.
    found = re.search(rb'System ROM Version (\d\.\d) \d\d/\d\d/\d\d(?:\d\d)?(?: ([AEJ]))?', rom)
    return (found[1].decode() if found else '1.0'), REGIONS[(found[2] or b'J').decode() if found else 'J']


def title(name): return re.sub(r'\s*[(\[][^)\]]*[)\]]', '', name).strip() or name


def game(cue):
    """One entry for all the discs of a game."""
    cues = disc_set(cue); serial = region = problem = identity = ''; size = 0
    try:
        size = sum(f.stat().st_size for c in cues for f in {t[4] for t in tracks(c)})
        code = re.fullmatch(r'([A-Z]{4})[_-]?(\d{3})\.?(\d{2})', inspect(cues[0])['boot'].replace('\\', '/').split('/')[-1].upper())
        if code: serial, region = f'{code[1]}-{code[2]}{code[3]}', REGIONS.get(code[1][2], '')
        identity = disc_id(cues[0])
    except (OSError, ValueError, KeyError, TypeError) as e: problem = str(e) or type(e).__name__
    numbers = [int(m[1]) for c in cues if (m := re.search(r'\(Disc (\d+)\)', c.name, re.I))]
    return dict(path=cues[0], cues=cues, title=title(cues[0].stem), serial=serial, region=region, discs=','.join(map(str, numbers)) or '1', size=size, problem=problem, id=identity)


def card(path):
    """Saves on a memory card, as the original menu names them. None: the card is still blank."""
    data = path.read_bytes()
    if len(data) != 0x20000 or data[:2] != b'MC': return None
    saves = []
    for n in range(1, 16):
        entry = data[n*128:n*128+128]
        if entry[0] != 0x51: continue                                    # only the first block of each save
        # The title follows the mark "SC", which is not required here: Tetris Plus writes the addresses of the two letters instead of the letters.
        name = data[n*0x2000+4:n*0x2000+68].split(b'\0\0')[0].rstrip(b'\0')
        try: name = ' '.join(unicodedata.normalize('NFKC', name.decode('shift_jis')).split())
        except UnicodeDecodeError: name = ''
        saves.append((name if name.isprintable() and name else entry[10:30].split(b'\0')[0].decode('ascii', 'replace'), int.from_bytes(entry[4:8], 'little')//0x2000))
    return saves


def show(*fields): print('\t'.join(re.sub(r'[\t\r\n]', ' ', str(f)) for f in fields), flush=True)


def listing():
    show('ps1-native', 1); extra = added(); exe = '.exe' if sys.platform == 'win32' else ''
    show('built', int((ROOT/f'build/ps1-session{exe}').exists() and (ROOT/f'build/ps1-console{exe}').exists()))
    try: show('compiler', compiler())
    except SystemExit: show('compiler', '')
    images, seen = [], set()
    for p in files(ROOT/'bios', '.bin', '.rom') + [p for p in extra if p.suffix.lower() in ('.bin', '.rom')]:
        found = p.exists() and firmware(p)
        if not found or (name := firmware_id(p)) in seen: continue
        seen.add(name); directory = ROOT/'.local/prepared'/name; images.append(directory); show('firmware', p, name, *found, int(ready(directory)))
    done = set()
    for p in files(ROOT/'games', '.cue') + [p for p in extra if p.suffix.lower() == '.cue']:
        p = p.resolve()
        if p in done: continue
        if not p.exists(): show('game', p, title(p.stem), '', '', 1, 0, 'File not found', '', 1); continue
        g = game(p); done |= set(g['cues'])
        show('game', g['path'], g['title'], g['serial'], g['region'], g['discs'], g['size'], g['problem'], g['id'], int(any(c in extra for c in g['cues'])))
        for d in images if g['id'] else []:
            if ready(d/('disc-'+g['id'])): show('ready', g['id'], d.name)
            if (picture := d/('disc-'+g['id'])/'picture.ppm').exists(): show('picture', g['id'], picture)
    for n in (1, 2):
        p = CARDS/f'card{n}.mcd'; saves = card(p) if p.exists() else None; show('card', n, p, int(saves is not None))
        for name, blocks in saves or []: show('save', n, name, blocks)


def add(path):
    """Register a CUE sheet, a firmware image or a folder with them. Anything inside games/ or bios/ is found by itself."""
    path = path.resolve(strict=True); fresh = []
    if path.is_dir(): found = files(path, '.cue') + [p for p in files(path, '.bin', '.rom') if firmware(p)]
    elif path.suffix.lower() == '.bin' and not firmware(path): found = [c for c in files(path.parent, '.cue') if path.name.lower() in c.read_text(encoding='utf-8-sig', errors='replace').lower()]
    else: found = [path] if path.suffix.lower() == '.cue' or firmware(path) else []
    if not found: return 'nothing'
    for p in found:
        if p.suffix.lower() == '.cue' and (problem := game(p)['problem']):
            if len(found) == 1: return 'problem\t' + problem
            continue
        inside = any(p.is_relative_to((ROOT/d).resolve()) for d in ('games', 'bios'))
        if p not in added() and not inside: fresh.append(p)
    save(added() + fresh); return f'added\t{len(fresh)}'


def save(paths): LIST.parent.mkdir(exist_ok=True); part = LIST.with_suffix('.part'); part.write_text(''.join(f'{p}\n' for p in paths), encoding='utf-8'); os.replace(part, LIST)


def main():
    a = argparse.ArgumentParser(description=__doc__); a.add_argument('action', choices=['list', 'add', 'remove']); a.add_argument('path', nargs='?', type=pathlib.Path); o = a.parse_args()
    if (o.action == 'list') == bool(o.path): a.error('add and remove need a path')
    if o.action == 'list': listing()
    elif o.action == 'add': print(add(o.path))
    else: gone = set(disc_set(o.path)) if o.path.exists() else {o.path}; save([p for p in added() if p not in gone])      # the list only, never the files


if __name__ == '__main__': sys.stdout.reconfigure(encoding='utf-8'); main(); print('@ - exit 0 0')
