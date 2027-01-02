#!/usr/bin/env python3
"""Provision Kitware CMake for the host without changing system settings."""
import argparse
import hashlib
import json
import shutil
import subprocess
import sys
import tarfile
import tempfile
import urllib.request
import zipfile
from pathlib import Path

from toolchain import ROOT, target

LOCK = json.loads((ROOT / "deps.lock.json").read_bytes())["cmake"]
VERSION = LOCK["version"]
BASE = f"https://github.com/Kitware/CMake/releases/download/v{VERSION}"
SHA256 = LOCK["sha256"]
CACHE = ROOT / ".local/toolchains"


def host_asset():
    return {
        "windows-x64": "windows-x86_64.zip",
        "windows-arm64": "windows-arm64.zip",
        "linux-x64": "linux-x86_64.tar.gz",
        "linux-arm64": "linux-aarch64.tar.gz",
        "macos-x64": "macos-universal.tar.gz",
        "macos-arm64": "macos-universal.tar.gz",
    }[target()]


def sha256(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def receipt_for(folder, binary, asset):
    exe = folder / binary
    return " ".join((SHA256[asset], sha256(exe), sha256(exe.with_stem("ctest"))))


def ensure_cmake(cache=CACHE):
    """Return the absolute path to the pinned cmake executable."""
    asset = host_asset()
    filename = f"cmake-{VERSION}-{asset}"
    prefix = filename.removesuffix(".zip").removesuffix(".tar.gz")
    dest = Path(cache).resolve() / prefix
    binary = Path("bin") / ("cmake.exe" if sys.platform == "win32" else "cmake")
    if sys.platform == "darwin":
        binary = Path("CMake.app/Contents") / binary
    receipt = ".kitware-sha256"
    if not dest.exists():
        dest.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=dest.parent) as temp:
            # An offline build may pre-seed the official archive alongside the installation.
            archive = dest.parent / filename
            if not archive.is_file():
                archive = Path(temp) / filename
                with urllib.request.urlopen(f"{BASE}/{filename}", timeout=90) as src, archive.open("wb") as out:
                    shutil.copyfileobj(src, out)
            if sha256(archive) != SHA256[asset]:
                raise RuntimeError(f"SHA-256 mismatch for {filename}")
            if filename.endswith(".zip"):
                with zipfile.ZipFile(archive) as bundle:
                    # The temporary staging path can exceed MAX_PATH even when
                    # the final installation fits. Keep long-path handling local.
                    target = str(Path(temp).resolve())
                    if target.startswith('\\\\'):
                        target = 'UNC' + target[1:]
                    bundle.extractall('\\\\?\\' + target)
            else:
                with tarfile.open(archive, "r:gz") as bundle:
                    bundle.extractall(temp, filter="data")
            staged = Path(temp) / prefix
            (staged / receipt).write_text(receipt_for(staged, binary, asset), encoding="ascii")
            try:
                staged.rename(dest)
            except OSError:
                if not dest.is_dir():
                    raise
    exe = dest / binary
    if (dest / receipt).read_text(encoding="ascii") != receipt_for(dest, binary, asset):
        raise RuntimeError(f"Invalid CMake installation at {dest}")
    output = subprocess.check_output([exe, "--version"], text=True, timeout=15)
    if output.splitlines()[0] != f"cmake version {VERSION}":
        raise RuntimeError(f"Unexpected CMake version at {exe}")
    return exe


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tool", choices=("cmake", "ctest"))
    parser.add_argument("args", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    command = ensure_cmake().with_stem(args.tool)
    sys.exit(subprocess.call([command, *args.args]))
