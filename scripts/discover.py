"""Find R3000A blocks in an image at its physical address. Kept apart from r3000.py so that better discovery does not retranslate code."""
from r3000 import MAXLEN, cut, dest, is_cti, s16, valid


def physical(v):
    """The physical address of a pointer into one of the segments that show RAM and ROM, or None."""
    return v & 0x1fffffff if v >> 29 in (0,4,5) else None

def plausible(image, pc, limit=400):
    """A pointer target qualifies only if straight-line decode reaches a transfer."""
    zeros = 0
    for i in range(limit):
        w = image.at(pc+4*i)
        if w is None or not valid(w): return False
        zeros = zeros+1 if not w else 0
        if zeros > 4: return False
        if is_cti(w):
            slot = image.at(pc+4*i+4)
            return slot is not None and valid(slot) and not is_cti(slot)
    return False

def computed(words):
    """Targets of a block that jumps to a constant base plus or minus an index, as unrolled copies do."""
    if len(words) < 3 or words[-2] >> 26 or words[-2] & 63 != 8: return []
    register, constants, base = words[-2] >> 21 & 31, {}, None
    for w in words[:-2]:
        op, rs, rt, low = w >> 26, w >> 21 & 31, w >> 16 & 31, w & 0xffff
        if op == 15: value, target = low << 16, rt
        elif op in (8,9) and rs in constants: value, target = constants[rs] + s16(low) & 0xffffffff, rt
        elif op == 13 and rs in constants: value, target = constants[rs] | low, rt
        else:
            value, target = None, dest(w)
            if target == register: base = constants.get(rs, constants.get(rt)) if op == 0 and w & 63 in (0x20,0x21,0x22,0x23) else None
        if value is None: constants.pop(target, None)
        else: constants[target] = value
    base = None if base is None or base & 3 else physical(base)
    return [] if base is None else [base + 4*i for i in range(-64, 65)]

def discover(image, roots, known, sweep=True):
    """Every block of an image that is not known yet. The sweep also follows whatever in the image looks like a pointer to code."""
    found, entry, covered = {}, set(roots), bytearray(len(image.words)+MAXLEN)
    work = list(roots)
    if sweep:
        lo, hi, seen, hi_reg = image.base, image.base+4*len(image.words), set(), {}
        for i, w in enumerate(image.words):
            pc = lo+4*i; cands = []
            p = physical(w)
            if p is not None and lo <= p < hi and not p & 3: cands.append(p)
            if w >> 26 == 15: hi_reg[w >> 16 & 31] = (i, w << 16 & 0xffffffff)
            elif w >> 26 in (8,9,13):
                h = hi_reg.get(w >> 21 & 31)
                if h and i-h[0] < 12:
                    v = (h[1] + s16(w & 0xffff) if w >> 26 != 13 else h[1] | w & 0xffff) & 0xffffffff
                    p = physical(v)
                    if p is not None and lo <= p < hi and not p & 3: cands.append(p)
            if w >> 16 == 0x27bd and w & 0x8000: cands.append(pc)       # addiu sp,sp,-n
            if w == 0x03e00008: cands.append(pc+8)
            for v in cands:
                if v not in seen:
                    seen.add(v)
                    if plausible(image, v): work.append(v)
    def follow():
        while work:
            pc = work.pop()
            if pc in found or image.at(pc) is None: continue
            got = cut(image, pc)
            if not got: continue
            words, succ, _ = got
            # Zero decodes as NOP: a long empty run is unloaded memory, not a path to follow.
            if pc not in entry and not any(words) and len(words) >= 8: continue
            found[pc] = tuple(words); i = pc-image.base >> 2; covered[i:i+len(words)] = b'\1'*len(words)
            work.extend(succ); work.extend(t for t in computed(words) if plausible(image, t))
    follow()
    if sweep:
        # Code that follows found code but that nothing visibly points to, such as the cases of a computed switch.
        near = 0
        for i, w in enumerate(image.words):
            if covered[i]: near = 1; continue
            if not w: near = near and near+1 if near < 8 else 0; continue
            if near and plausible(image, image.base+4*i): work.append(image.base+4*i); follow()
            near = 1 if covered[i] else 0
    return {b for b in found.items() if b not in known}
