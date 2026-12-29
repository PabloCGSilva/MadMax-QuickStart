# Quick Start for Mad Max (2015)

Start the game and you are back in your last save. No logo videos, no main menu, no button to press.

![Without the mod: legal screen, two logo videos, main menu, loading, playing. With Quick Start: legal screen, loading, playing.](docs/before_after.jpg)

**[Download](https://github.com/PabloCGSilva/MadMax-QuickStart/releases)**

**GOG and Steam, the same download.** On any other version of the game the mod does nothing.

**This is a beta.** Back up your saves.

## What it does

* When you start the game, the mod loads your last save by itself, as "Resume game" in the main menu does.
* You still see the first screen with the legal text while the game itself loads, and then a loading screen.
* It works once per start. **"Exit to main menu" in the pause menu still takes you to the main menu**, and you stay there: you can start
  a new game, load another save or change settings as always.
* With no save to load, the game starts the normal way.

On the test PC (GOG version) the game was playable about 23 seconds after launch. Without the mod, the main menu alone took more than 30 seconds. The Steam version, which opens more slowly, took about 38 seconds.

## Install

1. Copy `dinput8.dll` into the game folder, next to `AVAMain.exe` (GOG) or `MadMax.exe` (Steam). Skip this if you already have it, for example from another of my mods.
2. Copy the `scripts` folder into the game folder, so you end up with `<game folder>\scripts\QuickStart.asi` and `QuickStart.ini`.
3. Start the game.

To uninstall, delete `scripts\QuickStart.asi` and `scripts\QuickStart.ini` (and `QuickStart.log`).

## Setting

`scripts\QuickStart.ini`: `Enabled=1` is on. `Enabled=0` gives you the normal opening screens back without uninstalling.

## Compatibility

* Changes no game file.
* Tested together with Enhanced Garage, Enhanced Convoys + World Repop, Wasteland Storms and Thunderdome.

## Known limitations

* Not tested with a gamepad yet.
* Starting with no save at all was tested on GOG only.
* Not tested yet with a save made out on the road, or one that needs an add-on you don't have: please report how it goes.
* The loading screen may show its tip on a dark background, without the usual picture.

If something goes wrong, please report it with `scripts\QuickStart.log`.

## Build

Visual Studio 2022 (v143), `QuickStart.vcxproj`, Release x64.

## License

MIT, see `LICENSE`. Third-party code: `THIRD-PARTY-NOTICES.md`. Not affiliated with the makers of the game.
