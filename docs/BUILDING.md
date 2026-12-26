# Building BlurAddOns

For players there is nothing to build: the [Releases](https://github.com/C6G3/BlurAddOns/releases) have everything.

You need Visual Studio 2022 with "Desktop development with C++". In PowerShell, in the folder of the project:

```
.\build.ps1                                 builds the plugin and gets the ASI loader, both into the folder dist
.\install.ps1 -Game "[game folder]"         puts them into the game (close it first)
.\install.ps1 -Game "[game folder]" -Remove takes the plugin out again
```

Everything has to be 32-bit, like the game; the build refuses anything else.

## Tests

`.\build.ps1 -Test -Game "[game folder]"` tries everything against your `Blur.exe` without starting the game. The test
programs load its code and call the functions that the plugin uses; nothing in the folder of the game changes. This needs
[Python](https://www.python.org/) with NumPy and Pillow, and a graphics card for the pictures of the menus.

## What is where

| | |
| --- | --- |
| `src` | the plugin: `AddOns` brings cars into the game, `lua/addon_cars.lua` puts them into the menus, `Lan` and `Exchange` let the players of a LAN race see each other's, and `CarFiles` and `DataPack` check what comes from another PC |
| `src/Plugin.cpp` | also has `BlurAddOnsRead`, with which other plugins read a file of the add-on that brings a car, folder or `.pak`: BlurTriggers, for example |
| `scripts` | what goes into the game's `scripts` folder besides the plugin |
| `tools` | the programs the author makes the files of a car with |
| `tests` | the test programs |
| `third_party` | [MinHook](https://github.com/TsudaKageyu/minhook), and the licence of the ASI loader |

## A release

1. The version stands in `CMakeLists.txt`; `docs/releases/v<version>.md` is what the page of the release says.
2. Pushing a tag such as `v0.9.0` builds the zip and publishes it (`.github/workflows/release.yml`).

The ASI loader isn't a part of this repository: `tools/get_loader.ps1` takes the 32-bit `dinput8.dll` out of an official
release of [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) and compares its checksum.
