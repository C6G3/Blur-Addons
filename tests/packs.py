"""Tries your add-ons with the game's own code, without starting the game.

    python tests/packs.py "[game folder]"
    python tests/packs.py "[game folder]" --packed      as one file each, the way others would get them

Shows whether the game takes every pack, finds every file in the folder "addons", connects every sound and has every
picture in its menus; first as when it starts with them, then as when they come from another player in a LAN session.
Build the project first (build.ps1). Nothing in the folder of the game changes.
"""

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

PROJECT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(PROJECT / "tools"))
import make_car
import make_pak
import sound_files
from game_files import Archive

# The data packs the game reads when it starts, in its order.
GAME_PACKS = [
    *(rf"\gamedata\xt\{name}.bin" for name in (
        "racingphysics", "amax", "rldatabase", "air", "vehicles", "drivers", "driveranimation.animtrees",
        "driveranimation.cycles", "driveranimation.cyclegroups", "pickups", "crowd", "splitscreen", "scoring",
        "achievements", "socialnetworking", "dlc pack offer e deployed", "singleplayer")),
    r"\gamedata\levels\global\actorpack.xt",
    r"\gamedata\xt\finalracebook.bin",
]
SOUND_PACKS = [r"\gamedata\xt\audioentities.bin", r"\gamedata\xt\audio.bin"]  # it reads them later
PICTURES = [rf"\ui\data\{name}.bpr" for name in ("ui_common", "ui_font_eur", "ui_frontend")]  # for its menus


def sounds_of(add_ons):
    """{path: content} of the sound files of all add-ons."""
    found = {}
    for add_on in add_ons.iterdir():
        if add_on.name.startswith("_"):
            continue
        if add_on.is_dir():
            files = {name: content for name, (content, _) in make_pak.read_add_on(add_on).items()}
        elif add_on.suffix.lower() == ".pak":
            archive = Archive(add_on)
            files = {name: archive.read(name) for name in archive.names if name.startswith("\\audio\\")}
        else:
            continue
        found |= {name: content for name, content in files.items() if name.startswith("\\audio\\")}
    return found


def prepare(game, sounds, folder):
    """Puts everything into the folder that the test program needs of the game (tests/rig/GameData.hpp). `sounds` are the
    sound files of the add-ons."""
    data = dict(make_car.read_files(game))
    (folder / "packs").mkdir(parents=True)
    for place, path in enumerate(GAME_PACKS):
        (folder / "packs" / f"{place:02} {path.rsplit(chr(92), 1)[-1]}").write_bytes(data[path])

    archive = Archive(game / "cache" / "root.pak")
    lists = archive.read(r"\audio\datbanklists.wbl")
    lines = [line for line in lists.decode("latin-1").splitlines() if line.lower().startswith(("car_common", "reflection"))]
    lines += [line for name, content in sounds.items() if name.endswith(".wbl") for line in content.decode("latin-1").splitlines()]
    wanted = {r"\audio\datbanklists.wbl"} | {f"\\audio\\{word.lower()}" for line in lines for word in line.split(",") if word.endswith(".baf")}
    wanted |= {name for name in archive.names if name.startswith("\\audio\\dat\\")}
    files = {path: data[path] for path in SOUND_PACKS} | {name: archive.read(name) for name in [*(wanted - sounds.keys()), *PICTURES]}
    for name, content in files.items():
        target = folder / "files" / name[1:]
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(content)

    graphs = [sound_files.Graph(content) for name, content in sounds.items() if name.endswith(".dat")]
    played = [(graph.text(part.at), graph.text(part.at + 4)) for graph in graphs for part in graph.parts
              if part.kind in (*sound_files.LOOPS, *sound_files.ONE_SHOTS)]
    (folder / "sounds.txt").write_text("".join(f"{bank}\t{sound}\n" for bank, sound in dict.fromkeys(played)), encoding="latin-1")


def try_out(game, folder, add_ons, *more):
    """Lets the game read add-ons. `folder` comes from prepare(). Returns 0 when everything is fine."""
    program = PROJECT / "build/tests/Release/blur_packs.exe"
    if not program.exists():
        raise SystemExit("Run build.ps1 first.")
    return subprocess.run([program, game / "Blur.exe", folder, add_ons, *more]).returncode


def main():
    options = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    options.add_argument("game", type=Path, help="the folder with Blur.exe")
    options.add_argument("--addons", type=Path, help='another folder than "addons" in the folder of the game')
    options.add_argument("--packed", action="store_true", help="pack every add-on first (tools/make_pak.py) and try the files")
    given = options.parse_args()

    add_ons = given.addons or given.game / "addons"
    with tempfile.TemporaryDirectory(dir=PROJECT / "build") as folder:
        prepare(given.game, sounds_of(add_ons), Path(folder) / "game")
        if given.packed:
            (Path(folder) / "packed").mkdir()
            for add_on in (path for path in add_ons.iterdir() if path.is_dir() and not path.name.startswith("_")):
                (Path(folder) / "packed" / f"{add_on.name}.pak").write_bytes(make_pak.make_archive(make_pak.read_add_on(add_on)))
            add_ons = Path(folder) / "packed"
        results = []
        for title, more in (("The game starts with them", []), ("They come from another player", ["late"])):
            print(f"\n==== {title}\n", flush=True)
            results.append(try_out(given.game, Path(folder) / "game", add_ons, *more))
    return max(results)


if __name__ == "__main__":
    sys.exit(main())
