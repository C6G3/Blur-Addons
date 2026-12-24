# BlurAddOns

ASI plugin that brings new cars into Blur (2010, PC), next to the game's own. No file of the game is changed.

Each car has its own 3D model, name, maker's logo, picture, handling, colours, rims and engine sound. It is in the garage
and in the choice of cars before a race, in its class and unlocked from the start. In a race over the local network, others
who have this plugin get your car from you while you meet; everybody else sees one of the game's cars in its place.

## Install

1. Get the newest `BlurAddOns-….zip` from the [Releases](https://github.com/C6G3/Blur-Addons/releases) page.
2. Close Blur and unpack the zip into the game's folder, where `Blur.exe` is. There is a file `scripts\BlurAddOns.asi` then,
   and a folder `addons` for the cars.
3. Is there a `dinput8.dll` next to `Blur.exe`? If not, Blur needs an ASI loader first: take the one out of
   `Ultimate-ASI-Loader.zip` from [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases)
   (not the `_x64` one, because Blur is a 32-bit game) and put it there.

It needs version 1.2 of Blur. Any other `Blur.exe` leaves it switched off, and `scripts\BlurAddOns.log` says so.

[BlurScriptHook](https://github.com/C6G3/BlurScriptHook) (the console, for scripts) can be there as well, but it has to be
**0.8 or newer**: older ones bring the cars in themselves, and the two get in each other's way.

To take the plugin out again, delete `BlurAddOns.asi` and `BlurAddOns.ini` in `scripts`, and the folder `addons`.

## Cars

A car is a folder or a single `.pak` file. Put it into `addons` and start the game. To take it out, delete it, or put a `_`
in front of its name to switch it off. In a folder there is, for a car called `mycar`:

| | |
| --- | --- |
| `addons\mycar\*.bin` | what the game knows about the car: its class, how it drives, its colours, its maker |
| `addons\mycar\models\vehicles\mycar.model` | the 3D model, and in `wheels` its rims |
| `addons\mycar\audio` | what its engine and exhaust sound like |
| `addons\mycar\ui\data\mycar.bpr` | pictures for the menus: the car, and the maker's logo |
| `addons\mycar\loc\mycar.loc` | its name |
| `addons\mycar\addon.ini` | which car of the game stands in for it, and whether others may have it (below) |

When the game starts, the plugin lets it read all this together with its own data; `scripts\BlurAddOns.log` says what came
along. An add-on can only add: one that would replace something of the game is refused.

Where the game draws its own cars as blue silhouettes, an add-on car shows its picture. It can drive in every event, also
where the event doesn't allow its class; `AnyEvent=0` in `scripts\BlurAddOns.ini` changes that.

## Playing over the local network

Nothing has to be prepared. When you meet for a race and somebody has chosen an add-on car:

- **The others have this plugin:** the car travels to them while you wait for the race, and they see and hear the real one.
  It is kept in `addons\_received`, so the next time it is there at once. They can't drive it themselves; for that they need
  the car in their own `addons`.
- **They don't have it:** they see a car of the game in its place, the one named in `addon.ini` as `StandIn`. The same
  happens when the race begins before the car has arrived.

`Share=0` in a car's `addon.ini` keeps it to yourself. For all cars, `scripts\BlurAddOns.ini` has `Send`, `Receive`, the
largest size (`MaxSize`, 100 MB) and the UDP port (`Port`, 20105, the same on every PC). If Windows asks whether Blur may use
the network, allow private networks.

**Take cars only from people you trust**, just like files you download: the game reads them with code from 2010 that was
never meant for files from strangers. The plugin checks names, sizes and contents before it writes anything, and writes
nowhere but into `addons\_received`. `Receive=0` switches it off altogether.

Online, outside your own network, the plugin does nothing.

## Making a car

You need [Python](https://www.python.org/) with Pillow and NumPy (`pip install pillow numpy`), and this project's folder.

```
python tools\make_car.py list                                              the game's cars, colours and sounds
python tools\make_car.py new addons\mycar --from Koenigsegg_CCXR_Stock      starts a car as a copy of one of the game's
python tools\make_car.py build addons\mycar                                puts it into the game
```

With the game in another folder than `F:\Games\BLUR`, put `--game "D:\Games\Blur"` right after `make_car.py`.

`new` writes three files that you can read and change: `car.json` (name, maker, class, colours, cameras and everything
else), `handling.json` (weight, engine, gears, tyres) and `hinges.json` (where doors and bumpers swing). In `car.json` you
also name the car's files: `model` and `wheels` (3D models of Blur), `picture` and `badge` (`.png`). What you leave empty
stays that of the car it was made from, which is also its stand-in for others. `"share": false` becomes `Share=0`.

- **The 3D model** comes out of Blender with the add-on
  [Blender-Blur-Import-export](https://github.com/C6G3/Blender-Blur-Import-export). Start from the model of the car that you
  named with `--from`, and keep its parts and their names. [26Viewer](https://github.com/C6G3/26Viewer) takes it out of the
  game.
- **Rims** can also be made out of a wheel from elsewhere, without Blender: `tools\make_wheel.py` explains how.
- **One file for others:** `python tools\make_pak.py F:\Games\BLUR\addons\mycar` packs the folder into `mycar.pak`. You keep
  the folder, because loose files are easier to change; when both are there, the folder counts.
- **Try it without starting the game:** `python tests\packs.py "F:\Games\BLUR"` has the game's own code read your add-ons
  and names whatever is missing. It needs the project to be built once (below).

A model, a recording or a logo made by somebody else needs that person's permission before you give the car away.

### Its own sound

With a `sound.json` in the folder, the car sounds like the engine in your recordings: one of it standing still, one with the
revs going up, one going down, for the engine and the exhaust. `tools\make_sound.py` cuts the loops out that the game needs,
and explains the file. To listen before you start the game:

```
python tools\make_sound.py addons\mycar build\mycar.wav      up to 7,000 rpm and back
python tools\make_sound.py Dodge_V10 build\viper.wav          the same with a sound of the game, to compare
```

## Limits

- The game has room for the pictures of 5 add-ons. More cars work, without pictures of their own.
- In the garage every car plays one of the game's engines, because they share one file there; `AudioGarageID` in `car.json`
  says which. The car's own sound plays in races.
- A `gamedata` folder in an add-on is left out, because the game checks the signature of those files.

## What is tested

In the running game, on 24 December 2026, single player: a new car chosen in the garage, with its model, name, maker's logo
and picture, and driven in a race with its own handling and engine sound. (That was the same code as a part of
BlurScriptHook 0.7.)

**Not tried in the running game yet:** the network, and the choice of cars in split screen. Both were tried with the game's
own code outside the game: two programs play two PCs, the car travels from one to the other in half a second, and the race
starts with the real car on both; a third one without the plugin gets the stand-in. If you try it with two real PCs, please
[say how it went](https://github.com/C6G3/Blur-Addons/issues).

## Build it yourself

In PowerShell, in this folder: `.\build.ps1`, then with Blur closed `.\install.ps1`. With the game in another folder than
`F:\Games\BLUR`: `.\install.ps1 -Game "D:\Games\Blur"`. `.\install.ps1 -Remove` takes it out again.

You need Visual Studio 2022 with "Desktop development with C++". Everything has to be 32-bit; the build refuses anything
else. `.\build.ps1 -Test` tries everything against your `Blur.exe` without starting the game.

| | |
| --- | --- |
| `src` | the plugin: `AddOns` brings cars into the game, `Lan` and `Exchange` carry them over the network, `lua/addon_cars.lua` puts them into the menus |
| `scripts` | what goes into the game's `scripts` folder besides the plugin |
| `tools` | what makes cars, sounds, rims and `.pak` files |
| `tests` | the test programs |
| `third_party` | [MinHook](https://github.com/TsudaKageyu/minhook) |

Pushing a tag such as `v0.8.0` publishes the zip (`.github/workflows/release.yml`).

## Thanks

- [ThirteenAG](https://github.com/ThirteenAG/Ultimate-ASI-Loader) for the ASI loader and
  [TsudaKageyu](https://github.com/TsudaKageyu/minhook) for MinHook.
- The people who took Blur apart before: Aib0t (Bluriest, AMAX-EMU), tobii-dev (blur-lua-loader,
  blur-d3d9-hooks) and 7tg (blur-tr), who showed that `.asi` plugins work in Blur.

Blur belongs to Activision. This project contains no files of the game, and no cars.
