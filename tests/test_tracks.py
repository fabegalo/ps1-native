import pathlib, sys, tempfile, unittest
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]/'scripts'))
from tracks import disc_set, tracks


class Tracks(unittest.TestCase):
    def layout(self, sheet, **files):
        with tempfile.TemporaryDirectory() as t:
            t = pathlib.Path(t)
            for name, sectors in files.items(): (t/f'{name}.bin').write_bytes(bytes(2352*sectors))
            (t/'d.cue').write_text(sheet); return [r[:4] for r in tracks(t/'d.cue')]

    def test_split_files(self):
        sheet = 'FILE "a.bin" BINARY\nTRACK 01 MODE2/2352\nINDEX 01 00:00:00\nFILE "b.bin" BINARY\nTRACK 02 AUDIO\nINDEX 00 00:00:00\nINDEX 01 00:02:00\n'
        self.assertEqual(self.layout(sheet, a=20, b=160), [('data', 0, 20, 0), ('audio', 170, 10, 150*2352)])

    def test_single_file(self):
        sheet = 'FILE "a.bin" BINARY\nTRACK 01 MODE2/2352\nINDEX 01 00:00:00\nTRACK 02 AUDIO\nINDEX 00 00:00:20\nINDEX 01 00:00:30\nTRACK 03 AUDIO\nINDEX 01 00:00:40\n'
        self.assertEqual(self.layout(sheet, a=50), [('data', 0, 20, 0), ('audio', 30, 10, 30*2352), ('audio', 40, 10, 40*2352)])

    def test_unsupported_gap(self):
        with self.assertRaises(ValueError): self.layout('FILE "a.bin" BINARY\nTRACK 01 MODE2/2352\nINDEX 01 00:00:00\nTRACK 02 AUDIO\nPREGAP 00:02:00\nINDEX 01 00:00:20\n', a=50)


    def test_discs_of_one_game(self):
        with tempfile.TemporaryDirectory() as t:
            t = pathlib.Path(t).resolve(); names = ['Game (Disc 1) (v1)', 'Game (Disc 2) (v1)', 'Game (Disc 2) (v2)', 'Other (Disc 1) (v1)', 'Single']
            for n in names: (t/n).mkdir(); (t/n/f'{n}.cue').write_text('')
            both = [t/n/f'{n}.cue' for n in names[:2]]
            self.assertEqual(disc_set(both[1]), both); self.assertEqual(disc_set(t/'Single/Single.cue'), [t/'Single/Single.cue'])


if __name__ == '__main__': unittest.main()
