import pathlib, sys, tempfile, unittest
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]/'scripts'))
from library import card, firmware, title


class Library(unittest.TestCase):
    def setUp(self): folder = tempfile.TemporaryDirectory(); self.addCleanup(folder.cleanup); self.path = pathlib.Path(folder.name)/'image'

    def rom(self, text): self.path.write_bytes((b'Licensed by Sony Computer Entertainment Inc.\0'+text).ljust(0x80000, b'\0')); return firmware(self.path)

    def test_firmware_version_and_region(self):
        self.assertEqual(self.rom(b'System ROM Version 3.0 11/18/96 A'), ('3.0', 'NTSC-U'))
        self.assertEqual(self.rom(b'System ROM Version 2.0 05/10/95 E'), ('2.0', 'PAL'))
        self.assertEqual(self.rom(b'System ROM Version 1.1 01/22/1995'), ('1.1', 'NTSC-J'))
        self.assertEqual(self.rom(b''), ('1.0', 'NTSC-J'))

    def test_other_files_are_not_firmware(self):
        self.path.write_bytes(b'\0'*0x80000); self.assertIsNone(firmware(self.path))
        self.path.write_bytes(b'\0'*64); self.assertIsNone(firmware(self.path))

    def test_titles_drop_the_tags_of_image_names(self):
        self.assertEqual(title('Some Game 2 (USA) (Disc 1) (v1.1)'), 'Some Game 2'); self.assertEqual(title('(Demo)'), '(Demo)')

    def test_saves_of_a_memory_card(self):
        data = bytearray(0x20000); self.path.write_bytes(data); self.assertIsNone(card(self.path))
        data[:2] = b'MC'
        for n in range(1, 16): data[n*128] = 0xa0
        data[128] = 0x51; data[132:136] = (0x4000).to_bytes(4, 'little'); data[256] = 0x53          # one save in two blocks
        data[0x2000:0x2004] = b'SC\x11\x02'; name = 'ＴＥＳＴ　１'.encode('shift_jis'); data[0x2004:0x2004+len(name)] = name
        self.path.write_bytes(data); self.assertEqual(card(self.path), [('TEST 1', 2)])
        data[138:150] = b'BASLUS-00000'; data[0x2004:0x2006] = b'\xff\xff'; self.path.write_bytes(data); self.assertEqual(card(self.path), [('BASLUS-00000', 2)])


if __name__ == '__main__': unittest.main()
