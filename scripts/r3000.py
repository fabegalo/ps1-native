"""Offline R3000A discovery and lowering to C++. Never executes guest code."""
import struct
MAXLEN = 60
s16 = lambda v: (v ^ 0x8000) - 0x8000
SPECIAL = {0,2,3,4,6,7,8,9,12,13,16,17,18,19,24,25,26,27,32,33,34,35,36,37,38,39,42,43}
LOADS = {32,33,34,35,36,37,38}
STORES = {40,41,42,43,46}

def valid(w):
    op, s, f = w >> 26, w >> 21 & 31, w & 63
    if op == 0:
        if f not in SPECIAL: return False
        if f in (0,2,3) and s: return False
        if f == 8 and w >> 6 & 0x7fff: return False
        if f in (4,6,7,32,33,34,35,36,37,38,39,42,43) and w >> 6 & 31: return False
        return True
    if op == 1: return (w >> 16 & 31) in (0,1,16,17)
    if op in (6,7): return not w >> 16 & 31
    if op == 15: return not s
    if op == 16: return s in (0,4) and not w & 0x7ff or w == 0x42000010
    if op == 18: return bool(s & 16) or s in (0,2,4,6) and not w & 0x7ff
    return op in (2,3,4,5,8,9,10,11,12,13,14,50,58) or op in LOADS or op in STORES

def is_cti(w):
    op = w >> 26
    return 1 <= op <= 7 or op == 0 and w & 63 in (8,9)
def is_trap(w): return w >> 26 == 0 and w & 63 in (12,13)
def load_reg(w):
    op, s = w >> 26, w >> 21 & 31
    return w >> 16 & 31 if op in LOADS or op in (16,18) and s in (0,2) else 0
def dest(w):
    op, f = w >> 26, w & 63
    if load_reg(w): return load_reg(w)
    if op == 0: return 0 if f in (8,12,13,17,19,24,25,26,27) else w >> 11 & 31
    if op == 1: return 31 if w >> 16 & 16 else 0
    if op == 3: return 31
    return w >> 16 & 31 if 8 <= op <= 15 else 0

class Image:
    """One contiguous guest view: virtual base and bytes."""
    def __init__(self, base, data):
        self.base, self.words = base, struct.unpack(f'<{len(data)//4}I', data[:len(data)&~3])
    def at(self, pc):
        i = pc - self.base >> 2
        return self.words[i] if 0 <= i < len(self.words) and not pc & 3 else None

def cut(image, pc):
    """Words of the block at pc plus static successors, or None when it is not code."""
    words, succ, p = [], [], pc
    while True:
        w = image.at(p)
        if w is None or not valid(w):
            # A reserved word is reported at run time if reached; keep the prefix.
            return (words, succ, True) if words else None
        words.append(w)
        if is_cti(w):
            slot = image.at(p+4)
            if slot is None or not valid(slot) or is_cti(slot): return None
            words.append(slot)
            op = w >> 26
            if op in (2,3):
                succ.append((p+4 & 0xf0000000) | (w & 0x3ffffff) << 2)
                if op == 3: succ.append(p+8)
            elif op: succ += [p+4+(s16(w & 0xffff) << 2) & 0xffffffff, p+8]
            elif w & 63 == 9: succ.append(p+8)
            return words, succ, False
        if is_trap(w): return words, [p+4], False
        p += 4
        if w >> 26 == 16 and w >> 21 & 31 == 4 or len(words) >= MAXLEN:
            return words, [p], False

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

def discover(image, roots, known, sweep=True):
    found, stats, entry = {}, dict(indirect=0, pruned=0), set(roots)
    work = [(r, True) for r in roots]
    if sweep:
        lo, hi, seen, hi_reg = image.base, image.base+4*len(image.words), set(), {}
        for i, w in enumerate(image.words):
            pc = lo+4*i; cands = []
            if lo <= w < hi and not w & 3: cands.append(w)
            if w >> 26 == 15: hi_reg[w >> 16 & 31] = (i, w << 16 & 0xffffffff)
            elif w >> 26 in (8,9,13):
                h = hi_reg.get(w >> 21 & 31)
                if h and i-h[0] < 12:
                    v = (h[1] + s16(w & 0xffff) if w >> 26 != 13 else h[1] | w & 0xffff) & 0xffffffff
                    if lo <= v < hi and not v & 3: cands.append(v)
            if w >> 16 == 0x27bd and w & 0x8000: cands.append(pc)       # addiu sp,sp,-n
            if w == 0x03e00008: cands.append(pc+8)
            for v in cands:
                if v not in seen:
                    seen.add(v)
                    if plausible(image, v): work.append((v, False))
    while work:
        pc, sure = work.pop()
        if pc in found or image.at(pc) is None: continue
        got = cut(image, pc)
        if not got: stats['pruned'] += 1; continue
        words, succ, _ = got
        # Zero decodes as NOP: a long empty run is unloaded memory, not a path to follow.
        if pc not in entry and not any(words) and len(words) >= 8: stats['pruned'] += 1; continue
        found[pc] = tuple(words)
        if len(words) > 1 and words[-2] >> 26 == 0 and words[-2] & 63 in (8,9) and words[-2] >> 21 & 31 != 31: stats['indirect'] += 1
        work += [(s, sure) for s in succ]
    fresh = {(pc, w) for pc, w in found.items() if (pc, w) not in known}
    return found, fresh, stats

def emit(pc0, words, name):
    out = [f'static u32 {name}(Core&c){{']
    n, pend, k = len(words), None, 0
    R = lambda i: f'c.r[{i}]' if i else '0u'
    cti = next((i for i, w in enumerate(words) if is_cti(w)), None)
    nxt = None
    for i, w in enumerate(words):
        pc = pc0+4*i
        op, s, t, d, sh, f, iu = w >> 26, w >> 21 & 31, w >> 16 & 31, w >> 11 & 31, w >> 6 & 31, w & 63, w & 0xffff
        im = s16(iu) & 0xffffffff
        inslot = cti is not None and i == cti+1
        epc, bd = (pc-4, 'true') if inslot else (pc, 'false')
        commit = f'c.r[{pend[0]}]={pend[1]};' if pend else ''
        done = f'retire(c,{i+1});'
        fault = lambda code, bad='': f'{{{commit}{done}return c.host->' + (f'raiseAddress(c,{code},0x{epc:08x}u,{bd},{bad});}}' if bad else f'raise(c,{code},0x{epc:08x}u,{bd});}}')
        body, wr, ld = '', None, None
        ea = f'u32 a={R(s)}+0x{im:x}u;'
        if op == 0:
            if f in (0,2,3,4,6,7):
                amt = str(sh) if f < 4 else f'({R(s)}&31)'
                wr = (d, {0: f'{R(t)}<<{amt}', 2: f'{R(t)}>>{amt}', 3: f'(u32)((s32){R(t)}>>{amt})'}[f & 3])
            elif f in (8,9):
                body = f'nx={R(s)};'
                if f == 9: wr = (d, f'0x{pc+8 & 0xffffffff:x}u')
            elif f in (12,13): body = fault(8 if f == 12 else 9)
            elif f == 16: wr = (d, 'c.hi')
            elif f == 18: wr = (d, 'c.lo')
            elif f == 17: body = f'c.hi={R(s)};'
            elif f == 19: body = f'c.lo={R(s)};'
            elif f == 24: body = f'{{u64 x=(u64)((s64)(s32){R(s)}*(s64)(s32){R(t)});c.lo=(u32)x;c.hi=(u32)(x>>32);}}'
            elif f == 25: body = f'{{u64 x=(u64){R(s)}*{R(t)};c.lo=(u32)x;c.hi=(u32)(x>>32);}}'
            elif f == 26: body = (f'{{s32 x=(s32){R(s)},y=(s32){R(t)};if(y==0){{c.hi=(u32)x;c.lo=x<0?1u:0xffffffffu;}}'
                                  'else if(y==-1){c.lo=0u-(u32)x;c.hi=0;}else{c.lo=(u32)(x/y);c.hi=(u32)(x%y);}}')
            elif f == 27: body = f'{{u32 x={R(s)},y={R(t)};if(!y){{c.hi=x;c.lo=0xffffffffu;}}else{{c.lo=x/y;c.hi=x%y;}}}}'
            elif f in (32,34):
                body = f's32 q{i};if(__builtin_{"add" if f == 32 else "sub"}_overflow((s32){R(s)},(s32){R(t)},&q{i})){fault(12)}'
                wr = (d, f'(u32)q{i}')
            else:
                a, b = R(s), R(t)
                wr = (d, {33: f'{a}+{b}', 35: f'{a}-{b}', 36: f'{a}&{b}', 37: f'{a}|{b}', 38: f'{a}^{b}',
                          39: f'~({a}|{b})', 42: f'(s32){a}<(s32){b}', 43: f'{a}<{b}'}[f])
        elif op in (2,3):
            body = f'nx=0x{(pc+4 & 0xf0000000) | (w & 0x3ffffff) << 2:08x}u;'
            if op == 3: wr = (31, f'0x{pc+8 & 0xffffffff:x}u')
        elif op in (1,4,5,6,7):
            cond = {4: f'{R(s)}=={R(t)}', 5: f'{R(s)}!={R(t)}', 6: f'(s32){R(s)}<=0', 7: f'(s32){R(s)}>0',
                 1: f'(s32){R(s)}{">=" if t & 1 else "<"}0'}[op]
            body = f'nx=({cond})?0x{pc+4+(s16(iu) << 2) & 0xffffffff:08x}u:0x{pc+8 & 0xffffffff:08x}u;'
            if op == 1 and t & 16: wr = (31, f'0x{pc+8 & 0xffffffff:x}u')
        elif op == 8:
            body = f's32 q{i};if(__builtin_add_overflow((s32){R(s)},{s16(iu)},&q{i})){fault(12)}'
            wr = (t, f'(u32)q{i}')
        elif 9 <= op <= 15:
            a = R(s)
            wr = (t, {9: f'{a}+0x{im:x}u', 10: f'(s32){a}<{s16(iu)}', 11: f'{a}<0x{im:x}u', 12: f'{a}&0x{iu:x}u',
                      13: f'{a}|0x{iu:x}u', 14: f'{a}^0x{iu:x}u', 15: f'0x{iu << 16:x}u'}[op])
        elif op == 16:
            if s == 0: ld = (t, f'c.host->readCop0(c,{d})')
            elif s == 4: body = f'c.host->writeCop0(c,{d},{R(t)});'
            else: body = 'returnFromException(c);'
        elif op == 18:
            if s & 16: body = f'c.host->runGte(c,0x{w & 0x1ffffff:x}u);'
            elif s in (0,2): ld = (t, f'c.host->readGte(c,{d + (32 if s == 2 else 0)})')
            else: body = f'c.host->writeGte(c,{d + (32 if s == 6 else 0)},{R(t)});'
        elif op in LOADS or op in (50,):
            size, ext = {32: ('u8','(u32)(s32)(s8)'), 36: ('u8',''), 33: ('u16','(u32)(s32)(s16)'), 37: ('u16','')}.get(op, ('u32',''))
            if op in (34,38):
                base = (pend[1] if pend and pend[0] == t else f'(c.loadReg=={t}?c.loadValue:{R(t)})' if i == 0 and t else R(t))
                merge = (f'(o&(0x00ffffffu>>k))|(v<<(24-k))' if op == 34 else f'(o&~(0xffffffffu>>k))|(v>>k)')
                body = f'u32 l{i};{{{ea}u32 k=(a&3)*8,o={base},v=rd<u32>(c,a&~3u);l{i}={merge};}}'
            else:
                chk = {'u8': '', 'u16': f'if(a&1){fault(4,"a")}', 'u32': f'if(a&3){fault(4,"a")}'}[size]
                body = f'u32 l{i};{{{ea}{chk}l{i}={ext}rd<{size}>(c,a);}}'
            if op == 50: body += f'c.host->writeGte(c,{t},l{i});'
            else: ld = (t, None)
        elif op in STORES or op == 58:
            if op in (42,46):
                merge = f'(v&~(0xffffffffu>>(24-k)))|({R(t)}>>(24-k))' if op == 42 else f'(v&((1u<<k)-1u))|({R(t)}<<k)'
                body = f'{{{ea}u32 k=(a&3)*8,v=rd<u32>(c,a&~3u);wr<u32>(c,a&~3u,{merge});}}'
            else:
                size = {40: 'u8', 41: 'u16'}.get(op, 'u32')
                chk = {'u8': '', 'u16': f'if(a&1){fault(5,"a")}', 'u32': f'if(a&3){fault(5,"a")}'}[size]
                body = f'{{{ea}{chk}wr<{size}>(c,a,{f"c.host->readGte(c,{t})" if op == 58 else R(t)});}}'
        if ld and ld[1]: body = f'u32 l{i}={ld[1]};'
        dst = wr[0] if wr else ld[0] if ld else 0
        if is_cti(w): out.append('u32 nx;')
        if wr and wr[0]: body += f'const u32 w{i}={wr[1]};'
        # The previous load lands after this instruction read its operands.
        if i == 0: body += f'if(c.loadReg){{if(c.loadReg!={dst})c.r[c.loadReg]=c.loadValue;c.loadReg=0;}}' if dst else 'if(c.loadReg){c.r[c.loadReg]=c.loadValue;c.loadReg=0;}'
        if pend and pend[0] != dst: body += commit
        if wr and wr[0]: body += f'c.r[{wr[0]}]=w{i};'
        pend = (ld[0], f'l{i}') if ld and ld[0] else None
        out.append(body)
    if pend: out.append(f'c.loadReg={pend[0]};c.loadValue={pend[1]};')
    if not (is_trap(words[-1])):
        out.append(f'retire(c,{n});return {"nx" if cti is not None else f"0x{pc0+4*n & 0xffffffff:08x}u"};')
    return '\n'.join(out)+'}\n'
