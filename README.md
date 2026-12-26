# BlurAddOns

New cars for Blur (2010, PC), next to the game's own. No file of the game is changed.

Each car has its own 3D model, name, maker's logo, picture, handling, colours, rims and engine sound. You find it in the
garage and wherever you choose a car before a race, in its class and unlocked from the start. It works in races over your
local network, too.

## Install

1. Get the newest `BlurAddOns-….zip` from the [Releases](https://github.com/C6G3/BlurAddOns/releases) page.
2. Close Blur and unpack the zip into `[game folder]`, the folder where `Blur.exe` is. If Windows asks whether to replace
   `dinput8.dll`, say yes.

That's all. These are there now:

| | |
| --- | --- |
| `[game folder]\dinput8.dll` | the ASI loader, which loads plugins into the game |
| `[game folder]\scripts\BlurAddOns.asi` | the plugin |
| `[game folder]\addons` | the folder for your cars |

The ASI loader comes with the zip because it is easy to get the wrong one: Blur is a 32-bit game, and with a 64-bit
`dinput8.dll` nothing happens at all.

You need version 1.2 of Blur.

To take the plugin out again, delete `BlurAddOns.asi` and `BlurAddOns.ini` in `[game folder]\scripts`, and the folder
`addons`.

## Cars

A car is a folder or a single `.pak` file. Put it into `[game folder]\addons` and start the game. To take it out, delete it; to
switch it off, put a `_` in front of its name. There are no cars in the zip. Take them only from people you trust, like
everything you download.

Where the game draws its own cars as blue silhouettes, each of yours shows its picture. There is room for the pictures of
about 170 cars.

An add-on car can drive in every event, also where the event doesn't allow its class; `AnyEvent=0` in
`[game folder]\scripts\BlurAddOns.ini` changes that.

## Other plugins

They all work side by side, and none of them has to be there. An add-on car can bring something for each of them:

| | |
| --- | --- |
| [BlurAdvancedCamera](https://github.com/C6G3/BlurAdvancedCamera) | more views on your car, also from the driver's seat. The car says where your eyes belong; where you move the camera yourself comes first |
| [BlurTriggers](https://github.com/C6G3/BlurTriggers) | opens doors and lids with the mouse. The car can have things to click and sounds that only it has |
| [BlurCef](https://github.com/C6G3/BlurCEF) | web pages in the game. The car can have live dials and displays on its dashboard |
| [BlurScriptHook](https://github.com/C6G3/BlurScriptHook) | a console and Lua scripts. The car can have scripts of its own, which run while you drive it (0.12 or newer). In any case it has to be **0.8 or newer** |

In the folder of a car, the settings for a plugin stand in a file called like the plugin, for example `BlurTriggers.ini`.

## If something is wrong

Look into `[game folder]\scripts\BlurAddOns.log`. The plugin writes it anew whenever the game starts: which cars came along,
and what is wrong with the others.

- **There is no such file, or it is an old one:** the plugin wasn't loaded. Take `dinput8.dll` from the zip once more, it
  belongs next to `Blur.exe`. Security software sometimes removes it.
- **"This is not the Blur.exe the plugin was made for":** the game isn't version 1.2. The plugin stays switched off then.
- **A car is silent in the garage or sounds like another one:** in the garage all cars play one of the game's engines. The
  car's own sound plays in races.

## What is tested

In the running game, in December 2026: a new car chosen in the garage, with its model, name, maker's logo and picture, and
driven in races with its own handling and engine sound; the same car chosen in the lobby of a race over the local network and
driven from the start to the results, with one player. Also a car as a `.pak` file, with the places of its doors for BlurTriggers
and a wing that shakes after a crash.

Not tried in the running game yet, but with the game's own code outside it: such a race with several players, the choice of
cars in split screen, and 100 add-ons with pictures at once. If you try one of these, please
[say how it went](https://github.com/C6G3/BlurAddOns/issues).

## Thanks

- [ThirteenAG](https://github.com/ThirteenAG/Ultimate-ASI-Loader) for Ultimate ASI Loader, the `dinput8.dll` in the zip, and
  [TsudaKageyu](https://github.com/TsudaKageyu/minhook) for MinHook.
- The people who took Blur apart before: Aib0t (Bluriest, AMAX-EMU), tobii-dev (blur-lua-loader,
  blur-d3d9-hooks) and 7tg (blur-tr), who showed that `.asi` plugins work in Blur.

Blur belongs to Activision. This project contains no files of the game, and no cars. To build the plugin yourself, see
[docs/BUILDING.md](docs/BUILDING.md).
