"""Tries the pictures of many add-ons with the game's own code, without starting the game.

    python tests/pictures.py "[game folder]"

Makes 100 add-ons with nothing but a picture and a logo, as large as those of a car, and has the game look for each of
them in its menus. Every third add-on is a single file. Build the project first (build.ps1). Nothing in the folder of the
game changes.
"""

import sys
import tempfile
from pathlib import Path

import numpy

import packs
from packs import make_pak

import menu_files  # in tools, where packs.py looks too

COUNT = 100


def make_add_ons(folder):
    random = numpy.random.default_rng(1)
    for number in range(COUNT):
        pictures = {name: (menu_files.Image.fromarray(random.integers(0, 256, (*size, 4), numpy.uint8), "RGBA"), False)
                    for name, size in ((f"car {number}", (512, 512)), (f"logo {number}", (128, 256)))}
        add_on = folder / f"car{number:03}"
        (add_on / "ui" / "data").mkdir(parents=True)
        (add_on / "ui" / "data" / f"{add_on.name}.bpr").write_bytes(menu_files.picture_pack(pictures))
        if number % 3 == 0:  # when the folder and the file are there, the folder counts
            (folder / f"{add_on.name}.pak").write_bytes(make_pak.make_archive(make_pak.read_add_on(add_on)))
            add_on.rename(folder / f"_{add_on.name}")


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    game = Path(sys.argv[1])
    with tempfile.TemporaryDirectory(dir=packs.PROJECT / "build") as folder:
        packs.prepare(game, {}, Path(folder) / "game")
        make_add_ons(Path(folder) / "addons")
        return packs.try_out(game, Path(folder) / "game", Path(folder) / "addons")


if __name__ == "__main__":
    sys.exit(main())
