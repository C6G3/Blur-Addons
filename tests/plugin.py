"""Loads the finished plugin through the ASI loader into the game's code, without starting the game.

    python tests/plugin.py "[game folder]"
    python tests/plugin.py "[game folder]" --beside "../BlurScriptHook/dist/scripts/BlurScriptHook.asi"

The second one loads another plugin beside it. Makes a folder that looks like the game's, build/rig, with what is in dist:
the plugin and the ASI loader, as in the zip that everybody gets. Blur.exe is only read.
"""

import argparse
import shutil
import struct
import subprocess
import sys
import zlib
from pathlib import Path

PROJECT = Path(__file__).resolve().parent.parent
GARAGE = rb"Screens\Shared\Garage.lua" + b"\0"


def garage_script(exe):
    """The compiled script of the game's garage. Blur.exe has all scripts of its menus inside, packed: "BZUI"."""
    bundle = exe.rindex(b"BZUI", 0, exe.index(GARAGE))
    count = struct.unpack_from(">I", exe, bundle + 4)[0]
    names = bundle + 8 + 16 * count
    for i in range(count):
        name, start, size, _ = struct.unpack_from(">4I", exe, bundle + 8 + 16 * i)
        if exe.startswith(GARAGE, names + name):
            return zlib.decompress(exe[names + start:names + start + size])
    raise SystemExit("this Blur.exe has no script for the garage")


def main():
    options = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    options.add_argument("game", type=Path, help="the folder with Blur.exe")
    options.add_argument("--beside", type=Path, help="another .asi file that has to get along with it")
    given = options.parse_args()

    rig = PROJECT / "build" / "rig"
    shutil.rmtree(rig, ignore_errors=True)
    for folder in ("addons", "scripts/addons"):  # two packs that show whether the folders are found
        (rig / folder).mkdir(parents=True)
        (rig / folder / "test.bin").write_text("not a pack")
    for folder in ("addons/_cache/car-12345678/audio", "addons/_received/car-12345678"):  # from the last time
        (rig / folder).mkdir(parents=True)
        (rig / folder / "test.baf").write_text("something")
    shutil.copy(PROJECT / "build/tests/Release/blur_plugin.exe", rig)
    shutil.copy(PROJECT / "dist/dinput8.dll", rig)
    for file in filter(None, (PROJECT / "dist/scripts/BlurAddOns.asi", given.beside)):
        shutil.copy(file, rig / "scripts")
    for file in (PROJECT / "src/lua/addon_cars.lua", PROJECT / "tests/addon_cars_test.lua", PROJECT / "tests/garage_test.lua"):
        shutil.copy(file, rig)
    (rig / "Garage.luac").write_bytes(garage_script((given.game / "Blur.exe").read_bytes()))
    return subprocess.run([rig / "blur_plugin.exe", given.game / "Blur.exe"], cwd=rig).returncode


if __name__ == "__main__":
    sys.exit(main())
