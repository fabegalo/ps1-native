"""Find the programs stored on a disc and the address each one runs at, without running anything.

Executables carry their address in the header. Other code is linked to run at a fixed address that is not written
down: it is recovered from the calls inside it, because only the right address makes them land on function starts."""
import collections, pathlib, struct, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from r3000 import is_cti, valid
from tracks import tracks

RAM = 0x200000
RETURN = bytes.fromhex('0800e003')      # jr ra
GAP = 0x3000                            # data between two functions of one program
Program = collections.namedtuple('Program', 'name offset base data entry')


class Track:
    """User data of the data track, by sector."""
    def __init__(self, cue):
        _, _, self.count, self.offset, path = tracks(cue)[0]; self.stream = open(path, 'rb')

    def raw(self, first, count):
        self.stream.seek(self.offset + first*2352); return self.stream.read(max(0, min(count, self.count-first))*2352)

    def read(self, first, count):
        raw = self.raw(first, count); return b''.join(raw[i+24:i+2072] for i in range(0, len(raw), 2352))

    def extents(self):
        """Every file as (name, sector, size), then the stretches of the disc that belong to no file."""
        found, seen, root = [], set(), self.read(16, 1)[156:190]
        work = [('', *struct.unpack('<I4xI', root[2:14]))]
        while work:
            path, sector, size = work.pop()
            if sector in seen or size > 1 << 20: continue
            seen.add(sector); rows, at = self.read(sector, (size+2047)//2048), 0
            while at < len(rows):
                length = rows[at]
                if length < 34: at = (at//2048+1)*2048; continue
                row = rows[at:at+length]; at += length; label = row[33:33+row[32]]
                if len(label) == 1 and label[0] < 2: continue
                where, size = struct.unpack('<I4xI', row[2:14]); name = path+label.decode('ascii', 'replace').partition(';')[0]
                if where >= self.count: continue                 # an audio track listed as a file
                if row[25] & 2: work.append((name+'/', where, size))
                else: found.append((name, where, min(size, (self.count-where)*2048)))
        found.sort(key=lambda f: f[1]); at = 17; loose = []
        for _, sector, size in found:
            if sector > at: loose.append((f'sector {at}', at, (sector-at)*2048))
            at = max(at, sector+(size+2047)//2048)
        if at < self.count: loose.append((f'sector {at}', at, (self.count-at)*2048))
        return found+loose


def clusters(data):
    """Stretches dense in function returns, as (first, last) offsets of a return."""
    out, at = [], data.find(RETURN)
    while at >= 0:
        if not at & 3 and at+8 <= len(data):
            slot = struct.unpack_from('<I', data, at+4)[0]
            if valid(slot) and not is_cti(slot):
                if out and at-out[-1][1] <= GAP: out[-1][1] = at; out[-1][2] += 1
                else: out.append([at, at, 1])
        at = data.find(RETURN, at+1)
    return [c for c in out if c[2] >= 2]


def locate(words):
    """Yields (address of words[0], first and last word, score, next best score) for each program in these words, best first.
    The right address makes calls and jumps land on code starts. Programs stored back to back show up one after the other."""
    n = len(words); starts, labels, calls, jumps = set(), set(), collections.defaultdict(list), set()
    for i, w in enumerate(words):
        op = w >> 26
        if w == 0x03e00008:
            k = i+2
            while k < n and not words[k]: k += 1
            if k < n and valid(words[k]): starts.add(k)
        elif w >> 16 == 0x27bd and w & 0x8000: starts.add(i)
        if op in (2,3):
            target = w & 0x3ffffff
            if 0 < target < RAM >> 2 and i+1 < n and valid(words[i+1]): calls[target].append(i) if op == 3 else jumps.add(target)
        if 1 <= op <= 7 and op not in (2,3) and valid(w):
            to = i+1+((w & 0xffff ^ 0x8000)-0x8000)
            if 0 <= to < n: labels.add(to)
        if op == 2 or w == 0x03e00008: labels.add(i+2)
    labels |= starts; few = len(calls) < 40
    while True:
        score = collections.Counter()
        for t in sorted(calls)[:3000]:
            for s in starts: score[t-s] += 2
        if few:
            for t in jumps:
                for s in labels: score[t-s] += 1
        ranked = score.most_common(2)+[(0, 0)]*2; (base, best), (_, second) = ranked[:2]
        hits = [t for t in calls if t-base in starts]; seen = [t-base for t in hits]+[i for t in hits for i in calls[t]]
        yield base << 2, min(seen, default=0), max(seen, default=n-1), best, second
        for t in hits: del calls[t]
        few = False
        if not hits: return


def embedded(name, data, at=0):
    """Programs inside other data. Without an address, base is None and entry holds the two best scores."""
    for first, last, _ in clusters(data):
        low, high = max(0, first-0x800 & ~3), min(len(data) & ~3, last+0x800); found = 0
        for base, start, end, best, second in locate(struct.unpack_from(f'<{high-low >> 2}I', data, low)):
            good = best >= 6 and best >= 1.5*second
            if not good:
                if not found: yield Program(name, at+low, None, data[low:high], (best, second))
                break
            # The first program takes everything around it, a later one only what its own calls span.
            a, b = (low, high) if not found else (max(low, low+start*4-0x800), min(high, low+end*4+0x800)); a = max(a, low-base); found += 1
            yield Program(name, at+a, base+a-low, data[a:b], None)


def programs(cue):
    """Yields every program on a disc."""
    track = Track(cue)
    for name, sector, size in track.extents():
        count = (size+2047)//2048
        for part in range(0, count, 8192):                        # 16 MiB at a time, for large archives
            raw = track.raw(sector+part, min(8192+16, count-part))
            if raw.count(RETURN) < 2: continue
            data = b''.join(raw[i+24:i+2072] for i in range(0, len(raw), 2352))[:size-part*2048]; at = part*2048
            if not part and data[:8] == b'PS-X EXE':
                entry, _, base, length = struct.unpack_from('<4I', data, 16)
                yield Program(name, 0x800, base & 0x1fffffff, data[0x800:0x800+length], entry & 0x1fffffff); continue
            yield from embedded(name, data, at)


if __name__ == '__main__':
    for p in programs(sys.argv[1]):
        print(f'{p.name:34s} +{p.offset:07x} {len(p.data):7d} bytes  ' + (f'address {p.base:06x} (file start {p.base-p.offset & 0xffffffff:08x})' if p.base is not None else f'address unknown {p.entry}'))
