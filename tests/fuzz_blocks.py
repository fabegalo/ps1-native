"""Random valid blocks: the translator against the independent control. Usage: fuzz_blocks.py seed count [mutation]
A mutation plants a known defect in the translator, so the run must report mismatches."""
import pathlib, random, subprocess, sys
ROOT = pathlib.Path(__file__).resolve().parents[1]; sys.path.insert(0, str(ROOT/'scripts'))
import r3000
from prepare import FLAGS, compiler
from r3000 import emit, is_cti, valid

seed, count, mutation = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3] if len(sys.argv) > 3 else ''
R = random.Random(seed); out = ROOT/'.local/fuzz'/f'{seed}{mutation}'; out.mkdir(parents=True, exist_ok=True)
MUTATIONS = {'delay': ("if pend and pend[0] != dst: body += commit", "if pend: body = commit+body"),
             'lwl': ("(o&(0x00ffffffu>>k))", "(o&(0x00fffffeu>>k))"), 'div0': ("c.lo=x<0?1u:0xffffffffu", "c.lo=0xffffffffu"),
             'bd': ("(pc-4, 'true') if inslot", "(pc, 'false') if inslot"), 'overflow': ("s32 q{i};if(__builtin_add_overflow", "s32 q{i}=0;if(0&&__builtin_add_overflow")}
if mutation:
    source = (ROOT/'scripts/r3000.py').read_text(); a, b = MUTATIONS[mutation]; assert a in source
    scope = {}; exec(compile(source.replace(a, b), 'mutated', 'exec'), scope); emit = scope['emit']

regs = lambda: R.choice([0, 1, 2, 3, 4, 5, 6, 31, R.randrange(32)])
def ins(cti=False):
    while True:
        if cti: op = R.choice([0, 1, 2, 3, 4, 5, 6, 7])
        else: op = R.choice([0]*6+[8, 9, 10, 11, 12, 13, 14, 15, 16, 18]+[32, 33, 34, 35, 36, 37, 38]*2+[40, 41, 42, 43, 46, 50, 58])
        w = op << 26 | regs() << 21 | regs() << 16 | R.getrandbits(16)
        if op == 0:
            f = R.choice([8, 9] if cti else [0, 2, 3, 4, 6, 7, 12, 13]+[16, 17, 18, 19, 24, 25, 26, 27, 32, 33, 34, 35, 36, 37, 38, 39, 42, 43]*3)
            w = regs() << 21 | regs() << 16 | regs() << 11 | (R.randrange(32) << 6 if f < 4 else 0) | f
            if f < 4: w &= ~(31 << 21)
            if f == 8: w &= ~(0x7fff << 6)
        if op == 1: w = w & ~(31 << 16) | R.choice([0, 1, 16, 17]) << 16
        if op in (6, 7): w &= ~(31 << 16)
        if op == 15: w &= ~(31 << 21)
        if op == 16: w = 0x40000000 | regs() << 16 | R.choice([8, 12, 13, 14]) << 11
        if op == 18: w = 0x48000000 | R.choice([0, 2, 4, 6]) << 21 | regs() << 16 | regs() << 11
        if (32 <= op < 47 or op in (50, 58)) and R.random() < .7: w = w & ~0xffff & ~(31 << 21) | 7 << 21 | R.randrange(256)*R.choice([1, 2, 4])
        if valid(w) and is_cti(w) == cti: return w

source, table = ['#include "guest.h"\n'], []
for n in range(count):
    b = [ins() for _ in range(R.randrange(1, 9))]
    trap = next((i for i, w in enumerate(b) if r3000.is_trap(w)), None)
    if trap is not None: b = b[:trap+1]
    elif R.random() < .6: b += [ins(True), ins()]
    if r3000.is_trap(b[-1]) and len(b) > 1 and is_cti(b[-2]): b[-1] = 0
    source.append(emit(0x30000, b, f'b{n}')+f'static const u32 w{n}[]={{{",".join(map(hex, b))}}};\n'); table.append(f'{{0x30000u,{len(b)},w{n},b{n}}}')
source.append(f'extern const Block tests[];const Block tests[]={{{",".join(table)}}};extern const u32 testCount;const u32 testCount={count};')
(out/'blocks.cpp').write_text(''.join(source)); exe = out/'fuzz.exe'
runtime = sorted((ROOT/'src/runtime').glob('*.cpp'))
flags = [f for f in FLAGS if f != '-O2'] + ['-O1']; run = lambda *arguments: subprocess.run([str(x) for x in (compiler(), *flags, *arguments)], check=True)
run('-c', '-I', ROOT/'src/runtime', out/'blocks.cpp', '-o', out/'blocks.o')          # like a preparation, without the system's headers
flags = [f for f in flags if f not in ('-ffreestanding', '-nostdlibinc')] + (['-DNOMINMAX'] if sys.platform == 'win32' else [])
run('-I', ROOT/'src/runtime', out/'blocks.o', ROOT/'tests/native/fuzz.cpp', *runtime, '-o', exe)
result = subprocess.run([str(exe), str(seed)], capture_output=True, text=True, timeout=60)
print(f'seed {seed}, mutation {mutation or "none"}: {result.stdout.strip()}')
sys.exit((result.returncode == 0) if mutation else result.returncode)
