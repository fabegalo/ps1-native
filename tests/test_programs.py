import pathlib, random, struct, sys, unittest
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]/'scripts'))
from programs import embedded


def program(base, seed, functions=12):
    """Functions of different lengths that call each other, linked to run at base."""
    R = random.Random(seed); sizes = [R.randrange(6, 30) for _ in range(functions)]; at = [base+4*sum(sizes[:i]) for i in range(functions)]; words = []
    for n, size in enumerate(sizes):
        words += [0x27bdffe8, 0x0c000000 | at[(n*5+3) % functions] >> 2, 0]+[0x24420000 | R.randrange(1, 999) for _ in range(size-6)]+[0x8fbf0010, 0x03e00008, 0x27bd0018]
    return struct.pack(f'<{len(words)}I', *words)


class Programs(unittest.TestCase):
    def test_address_comes_from_the_calls(self):
        data = b'\xff'*0x4000+program(0x1c0000, 1)+b'\xff'*0x4000; found, = embedded('x', data)
        self.assertEqual(found.base-found.offset, 0x1c0000-0x4000)

    def test_two_programs_back_to_back(self):
        first = program(0x30000, 2, 40); found = list(embedded('x', first+program(0x500, 3)))
        self.assertEqual({p.base-p.offset for p in found}, {0x30000, 0x500-len(first)})

    def test_unknown_address_is_reported(self):
        lonely = struct.pack('<4I', 0x24420001, 0x24420002, 0x03e00008, 0)*4; found, = embedded('x', lonely)
        self.assertIsNone(found.base)


if __name__ == '__main__': unittest.main()
