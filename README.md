# ps1-native

A PlayStation project for native, offline recompilation. **Disc inspection works today. BIOS boot and gameplay are still in development.**

## Local setup

Run `python scripts/ps1.py scan` with Python 3.10 or later. This creates two local directories.

- **games/** holds your disc images. Keep a CUE sheet and all its BIN tracks together in one folder per disc. Uncompressed 2048-byte ISO images are also accepted.
- **bios/** is reserved for your original console firmware. The current inspector does not load a BIOS.

Run the scan again to update `.local/catalog.json`. A rejected file is reported individually. To inspect a single image without writing a catalog, use `python scripts/ps1.py inspect "games/Disc/Disc.cue"`.

The inspector reads the ISO 9660 directory, resolves the boot executable, validates its RAM range and hashes the executable. It leaves the disc in place. Audio tracks are counted for disc layout only.

[Current evidence and next test](STATUS.md) · [PlayStation disc reference](https://psx-spx.consoledev.net/cdromfileformats/)

Run the synthetic tests with `python -B -m unittest discover -s tests`.
