"""Loads the finished plugin through the ASI loader into the game's code, without starting the game.

    python tests/plugin.py "F:/Games/BLUR"
    python tests/plugin.py "F:/Games/BLUR" --beside "../BlurScriptHook/dist/scripts/BlurScriptHook.asi"

The second one loads another plugin beside it. Makes a folder that looks like the game's, build/rig. Blur.exe is only
read, dinput8.dll (the ASI loader) is copied.
"""

import argparse
import shutil
import subprocess
import sys
from pathlib import Path

PROJECT = Path(__file__).resolve().parent.parent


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
    shutil.copy(PROJECT / "build/tests/Release/blur_plugin.exe", rig)
    shutil.copy(given.game / "dinput8.dll", rig)
    for file in (PROJECT / "build/src/Release/BlurAddOns.asi", given.game / "scripts/global.ini", given.beside):
        if file and file.exists():
            shutil.copy(file, rig / "scripts")
    for file in (PROJECT / "src/lua/addon_cars.lua", PROJECT / "tests/addon_cars_test.lua"):
        shutil.copy(file, rig)
    return subprocess.run([rig / "blur_plugin.exe", given.game / "Blur.exe"], cwd=rig).returncode


if __name__ == "__main__":
    sys.exit(main())
