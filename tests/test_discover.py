import pathlib, struct, sys, unittest
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]/'scripts'))
from discover import discover
from r3000 import Image

BASE = 0x10000


class Discover(unittest.TestCase):
    def blocks(self, words, sweep=False): return set(pc for pc, _ in discover(Image(BASE, struct.pack(f'<{len(words)}I', *words)), [BASE], set(), sweep))

    def test_jump_into_an_unrolled_copy(self):
        # lui t0,0x8001; addiu t0,t0,0x24; sll at,a2,2; subu t0,t0,at; jr t0; nop; three stores; jr ra; nop
        copy = [0x3c088001, 0x25080024, 0x00060880, 0x01014023, 0x01000008, 0, 0xaca00000, 0xaca00004, 0xaca00008, 0x03e00008, 0]
        self.assertTrue({BASE+0x18, BASE+0x1c, BASE+0x20, BASE+0x24} <= self.blocks(copy))
        loaded = list(copy); loaded[3] = 0x8d080000        # lw t0,0(t0): the target comes from memory, not from the constant
        self.assertNotIn(BASE+0x1c, self.blocks(loaded))

    def test_code_nothing_points_to(self):
        # jr v0; nop, then a case that ends in jr ra, two empty words and text
        words = [0x00400008, 0, 0x24020001, 0x03e00008, 0, 0, 0, 0x6c6c6548, 0x6f77206f]
        self.assertEqual(self.blocks(words), {BASE}); self.assertEqual(self.blocks(words, True), {BASE, BASE+8})


if __name__ == '__main__': unittest.main()
