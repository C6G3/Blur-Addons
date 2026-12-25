# BlurAddOns

New cars for Blur (2010, PC), next to the game's own. No file of the game is changed.

Each car has its own 3D model, name, maker's logo, picture, handling, colours, rims and engine sound. You find it in the
garage and wherever you choose a car before a race, in its class and unlocked from the start. In a race over the local
network, others who have this plugin get your car from you while you meet; everybody else sees one of the game's cars in its
place.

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

You need version 1.2 of Blur. [BlurScriptHook](https://github.com/C6G3/BlurScriptHook), the console for Blur, can be there as
well, but it has to be **0.8 or newer**.

To take the plugin out again, delete `BlurAddOns.asi` and `BlurAddOns.ini` in `[game folder]\scripts`, and the folder
`addons`.

## Cars

A car is a folder or a single `.pak` file. Put it into `[game folder]\addons` and start the game. To take it out, delete it; to
switch it off, put a `_` in front of its name. There are no cars in the zip.

Where the game draws its own cars as blue silhouettes, each of yours shows its picture. There is room for the pictures of
about 170 cars.

An add-on car can drive in every event, also where the event doesn't allow its class; `AnyEvent=0` in
`[game folder]\scripts\BlurAddOns.ini` changes that.

**Take cars only from people you trust**, just like other files you download.

## Playing over the local network

Nothing has to be prepared. When you meet for a race and somebody has chosen an add-on car:

- **The others have this plugin:** the car travels to them while you wait for the race, and they see and hear the real one.
  It is kept in `[game folder]\addons\_received`, so the next time it is there at once. They can't drive it themselves; for
  that they need the car in their own `addons`.
- **They don't have it:** they see a car of the game in its place. The same happens when the race begins before the car has
  arrived.

`Share=0` in the file `addon.ini` of a car keeps it to yourself. For all cars, `[game folder]\scripts\BlurAddOns.ini` has
`Send`, `Receive`, the largest size (`MaxSize`, 100 MB) and the UDP port (`Port`, 20105, the same on every PC). If Windows
asks whether Blur may use the network, allow private networks.

The game reads cars with code from 2010 that was never meant for files from strangers. The plugin checks the names, sizes
and contents of what arrives before it writes anything, and writes nowhere but into `addons\_received`. `Receive=0` switches
it off altogether. Online, outside your own network, the plugin does nothing.

## If something is wrong

Look into `[game folder]\scripts\BlurAddOns.log`. The plugin writes it anew whenever the game starts: which cars came along,
and what is wrong with the others.

- **There is no such file, or it is an old one:** the plugin wasn't loaded. Take `dinput8.dll` from the zip once more, it
  belongs next to `Blur.exe`. Security software sometimes removes it.
- **"This is not the Blur.exe the plugin was made for":** the game isn't version 1.2. The plugin stays switched off then.
- **A car is silent in the garage or sounds like another one:** in the garage all cars play one of the game's engines. The
  car's own sound plays in races.

## What is tested

In the running game, on 24 December 2026, single player: a new car chosen in the garage, with its model, name, maker's logo
and picture, and driven in a race with its own handling and engine sound. (That was the same code as a part of
BlurScriptHook 0.7.)

Not tried in the running game yet, but with the game's own code outside it: the network, the choice of cars in split screen,
and 100 add-ons with pictures at once. If you try one of these, please
[say how it went](https://github.com/C6G3/BlurAddOns/issues).

## Thanks

- [ThirteenAG](https://github.com/ThirteenAG/Ultimate-ASI-Loader) for Ultimate ASI Loader, the `dinput8.dll` in the zip, and
  [TsudaKageyu](https://github.com/TsudaKageyu/minhook) for MinHook.
- The people who took Blur apart before: Aib0t (Bluriest, AMAX-EMU), tobii-dev (blur-lua-loader,
  blur-d3d9-hooks) and 7tg (blur-tr), who showed that `.asi` plugins work in Blur.

Blur belongs to Activision. This project contains no files of the game, and no cars. To build the plugin yourself, see
[docs/BUILDING.md](docs/BUILDING.md).
