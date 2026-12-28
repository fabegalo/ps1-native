import pathlib, sys, tempfile, threading, unittest
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]/'scripts'))
from unittest.mock import patch, Mock
from prepare import apple_compiler, patiently


class AppleTools(unittest.TestCase):
    def test_scan_never_requests_installation(self):
        with patch('prepare.subprocess.run', return_value=Mock(returncode=1)) as call:
            with self.assertRaises(SystemExit): apple_compiler()
            call.assert_called_once_with(['/usr/bin/xcode-select', '-p'], capture_output=True)

    def test_prepare_waits_for_the_compiler_and_sdk(self):
        results = [1, 0, 0, 0, 1, 0, 0, 0]
        with patch('prepare.subprocess.run', side_effect=[Mock(returncode=rc) for rc in results]) as run, \
             patch('prepare.time.sleep') as wait, patch('prepare.tell') as progress:
            self.assertEqual(apple_compiler(True), pathlib.Path('/usr/bin/clang++'))
            progress.assert_called_once_with('tools')
            self.assertEqual(run.call_args_list[1].args[0], ['/usr/bin/xcode-select', '--install'])
            self.assertEqual(wait.call_count, 2)

    def test_rejected_setup_does_not_report_success(self):
        with patch('prepare.subprocess.run', return_value=Mock(returncode=1)):
            with self.assertRaises(SystemExit): apple_compiler(True)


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
