"""Describe a disc's tracks for the runtime: one line per track with kind, first sector, sectors, byte offset and file."""
import pathlib, re, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from ps1 import data_track

RAW = 2352


def tracks(cue):
    cue = pathlib.Path(cue).resolve(strict=True)
    if data_track(cue).mode != 'MODE2/2352': raise ValueError('Running a disc needs raw 2352-byte sectors (MODE2/2352)')
    found, base, file, sectors = [], 0, None, 0
    for line in cue.read_text(encoding='utf-8-sig').splitlines():
        words = line.split()
        if not words: continue
        word = words[0].upper()
        if word == 'FILE':
            base += sectors; file = cue.parent/re.fullmatch(r'\s*FILE\s+("[^"]+"|\S+)\s+BINARY\s*', line, re.I)[1].strip('"'); size = file.stat().st_size
            if size % RAW: raise ValueError(f'Truncated track file {file.name}')
            sectors = size//RAW
        elif word == 'TRACK': found.append(dict(kind='data' if words[2].upper() != 'AUDIO' else 'audio', file=file, base=base, total=sectors))
        elif word in ('PREGAP', 'POSTGAP'): raise ValueError(f'{word} is not supported yet')
        elif word == 'INDEX':
            m, s, f = map(int, words[2].split(':')); at = (m*60+s)*75+f; t = found[-1]
            t.setdefault('start', at)                  # index 0, when present, belongs to this track's gap
            if int(words[1]) == 1: t['index'] = at
    out = []
    for t, after in zip(found, found[1:]+[None]):
        end = after['start'] if after and after['file'] == t['file'] else t['total']
        if not 0 <= t['index'] < end <= t['total']: raise ValueError('Invalid track layout')
        out.append((t['kind'], t['base']+t['index'], end-t['index'], t['index']*RAW, t['file']))
    return out


def disc_set(cue):
    """Every disc of the same game, in order: images whose names differ only in the number of "(Disc N)"."""
    cue = pathlib.Path(cue).resolve(strict=True); number = re.compile(r'\(Disc (\d+)\)', re.I)
    if not number.search(cue.name): return [cue]
    same = lambda p: number.sub('(Disc)', p.name).lower() == number.sub('(Disc)', cue.name).lower()
    folders = [cue.parent] + ([p for p in sorted(cue.parent.parent.iterdir()) if p.is_dir()] if number.search(cue.parent.name) else [])
    found = {int(number.search(p.name)[1]): p.resolve() for f in reversed(folders) for p in f.glob('*.[cC][uU][eE]') if same(p)}
    found[int(number.search(cue.name)[1])] = cue
    return [found[n] for n in sorted(found)]


def write(cue, destination):
    destination.write_text(''.join(f'{k} {first} {count} {offset} {file}\n' for k, first, count, offset, file in tracks(cue)), encoding='utf-8')
