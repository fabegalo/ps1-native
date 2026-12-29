"""Use a package as a new user would: extract it, add a console firmware in the launcher, prepare it and turn it on.
The firmware is a small program written here, so no original content is needed. Accepts an archive or an extracted folder."""
import os, pathlib, shutil, struct, subprocess, sys, tarfile, tempfile, zipfile
WINDOWS = sys.platform == 'win32'
COLOUR = 0x3060c0                                                        # red in the low bits


def firmware():
    """Fills the screen with one colour through the console's graphics chip, then waits."""
    words = [0x3c081f80]                                                 # lui t0,0x1f80
    def send(port, value): words.extend([0x3c090000 | value >> 16, 0x35290000 | value & 0xffff, 0xad090000 | port])
    for value in (0x00000000, 0x08000001, 0x06c60260, 0x07040010, 0x05000000, 0x03000000): send(0x1814, value)
    for value in (0x02000000 | COLOUR, 0x00000000, 0x00f00140): send(0x1810, value)
    wait = 0x0bf00000 | len(words); words.extend([wait, 0])              # j to itself
    rom = bytearray(struct.pack(f'<{len(words)}I', *words)); rom.extend(bytes(0x80000-len(rom))); rom[0x180:0x188] = struct.pack('<2I', 0x0bf00060, 0)
    text = b'Test program, not by Sony Computer Entertainment\0System ROM Version 1.1 01/01/95 A\0'; rom[0x1000:0x1000+len(text)] = text; return bytes(rom)


def main():
    given = pathlib.Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as t:
        t = pathlib.Path(t).resolve()/'Meus jogos é 日本'; t.mkdir()     # a space, an accent and letters of another script
        if given.is_dir(): folder = pathlib.Path(shutil.copytree(given, t/given.name, symlinks=True))
        else:
            with (zipfile.ZipFile(given) if given.suffix == '.zip' else tarfile.open(given)) as a: a.extractall(t)
            folder, = t.iterdir()
        content = [p.name for d in ('bios', 'games') for p in (folder/d).iterdir()]; assert content == ['README.txt']*2, content
        (t/'test.bin').write_bytes(firmware()); (folder/'.local').mkdir(exist_ok=True); (folder/'.local/launcher.txt').write_bytes(b'language=en\r\n')
        # Nothing of this computer's tools can be found, only what the system itself has.
        env = {k: v for k, v in os.environ.items() if k in ('SystemRoot', 'TEMP', 'TMP', 'HOME', 'TMPDIR')}
        env.update(PATH=os.environ['SystemRoot'] + r'\System32' if WINDOWS else '/usr/bin:/bin', SDL_VIDEO_DRIVER='dummy', SDL_RENDER_DRIVER='software', SDL_AUDIO_DRIVER='dummy')
        exe = '.exe' if WINDOWS else ''

        def launcher(steps, *more):
            r = subprocess.run([str(folder/f'ps1-native{exe}'), '--try', steps, *more], env=env, capture_output=True, timeout=280)
            print(steps, 'exit', r.returncode, (r.stdout + r.stderr).decode('utf-8', 'replace').strip()); assert r.returncode == 0
        for name in ('native_achievements', 'rcheevos'): assert (folder/f'licenses/{name}.txt').stat().st_size > 100
        launcher('Settings,RetroAchievements,Close')
        launcher(f'+{t/"test.bin"},Prepare the console'); prepared, = (folder/'.local/prepared').iterdir(); assert (prepared/'ready').exists()
        launcher('Turn on the console', '--session', '--frames 120'); print('prepared and started from the launcher')
        module, = prepared.glob('module.[ds][lyo]*'); r = subprocess.run([str(folder/f'bin/ps1-console{exe}'), '--bios', str(t/'test.bin'), '--module', str(module), '--frames', '30', '--images', str(t/'picture-')], env=env, capture_output=True, timeout=60)
        head, pixels = (t/'picture-last.ppm').read_bytes().split(b' 255\n', 1); middle = pixels[len(pixels)//2 - len(pixels)//2 % 3:][:3]
        want = bytes((COLOUR >> s & 0xf8) for s in (0, 8, 16)); print('picture', head, middle.hex(), 'expected about', want.hex()); assert r.returncode == 0 and all(abs(a-b) < 9 for a, b in zip(middle, want))


if __name__ == '__main__': sys.stdout.reconfigure(encoding='utf-8'); main(); print('package works')
