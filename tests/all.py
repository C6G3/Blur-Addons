"""Runs all tests: python tests/all.py "[game folder]"

Build the project first (build.ps1). Nothing in the folder of the game changes.
"""

import subprocess
import sys
import tempfile
from pathlib import Path

PROJECT = Path(__file__).resolve().parent.parent


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    game, tests = sys.argv[1], PROJECT / "tests"
    results = {"the places of the cameras": subprocess.run([PROJECT / "build/tests/Release/camera_test.exe"]).returncode}
    with tempfile.TemporaryDirectory(dir=PROJECT / "build") as folder:
        results["files with pictures"] = subprocess.run([PROJECT / "build/tests/Release/pictures_test.exe", folder]).returncode
        results["cars from PC to PC"] = subprocess.run([PROJECT / "build/tests/Release/exchange_test.exe", folder]).returncode
    results["the plugin in the ASI loader"] = subprocess.run([sys.executable, tests / "plugin.py", game]).returncode
    results["the pictures of 100 add-ons"] = subprocess.run([sys.executable, tests / "pictures.py", game]).returncode
    if any(path.is_dir() and not path.name.startswith("_") for path in (Path(game) / "addons").glob("*")):
        results["your add-ons"] = subprocess.run([sys.executable, tests / "packs.py", game]).returncode
        results["your add-ons as single files"] = subprocess.run([sys.executable, tests / "packs.py", game, "--packed"]).returncode
        results["a LAN session with your add-ons"] = subprocess.run([sys.executable, tests / "lan.py", game]).returncode
    else:
        print("There is nothing in your folder addons, so the tests with cars are left out.")
    print()
    for name, result in results.items():
        print(f"{'ok  ' if result == 0 else 'FAIL'}  {name}")
    return max(results.values())


if __name__ == "__main__":
    sys.exit(main())
