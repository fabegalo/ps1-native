import pathlib, sys, tempfile, threading, unittest
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]/'scripts'))
from prepare import patiently


class Patiently(unittest.TestCase):
    @unittest.skipUnless(sys.platform == 'win32', 'other systems let an open file be removed')
    def test_a_file_another_program_holds_for_a_moment(self):
        with tempfile.TemporaryDirectory() as t:
            path = pathlib.Path(t)/'new'; path.write_text('x'); held = open(path)
            with self.assertRaises(PermissionError): path.unlink()
            threading.Timer(.5, held.close).start(); patiently(path.unlink); self.assertFalse(path.exists())

    def test_other_errors_are_not_repeated(self):
        calls = []
        def missing(): calls.append(1); raise FileNotFoundError
        with self.assertRaises(FileNotFoundError): patiently(missing)
        self.assertEqual(len(calls), 1)


if __name__ == '__main__': unittest.main()
