"""Tries a LAN session with an add-on car: two programs with the game's own code play two PCs. One has your add-ons, the
other one none.

    python tests/lan.py "F:/Games/BLUR"

Build the project first (build.ps1). Nothing in the folder of the game changes.
"""

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

import packs


def main():
    options = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    options.add_argument("game", type=Path, help="the folder with Blur.exe")
    options.add_argument("--addons", type=Path, help='another folder than "addons" in the folder of the game')
    given = options.parse_args()

    program = packs.PROJECT / "build/tests/Release/blur_lan.exe"
    if not program.exists():
        raise SystemExit("Run build.ps1 first.")
    add_ons = given.addons or given.game / "addons"
    with tempfile.TemporaryDirectory(dir=packs.PROJECT / "build") as folder:
        folder = Path(folder)
        packs.prepare(given.game, packs.sounds_of(add_ons), folder / "game")
        (folder / "received").mkdir()
        logs = [folder / f"output {number}.txt" for number in (1, 2)]
        running = [subprocess.Popen([program, given.game / "Blur.exe", folder / "game", add_ons, folder / "received", str(number)], stdout=log.open("w"))
                   for number, log in zip((1, 2), logs)]
        results = [process.wait() for process in running]
        for number, log in zip((1, 2), logs):
            print(f"\n==== PC {number}\n\n{log.read_text(encoding='utf-8', errors='replace')}")
    return max(results)


if __name__ == "__main__":
    sys.exit(main())
