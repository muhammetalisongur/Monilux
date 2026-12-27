# Monilux

**Monitor brightness and power for Windows 10 and 11, from the notification area.**

[![Build](https://github.com/muhammetalisongur/Monilux/actions/workflows/build.yml/badge.svg)](https://github.com/muhammetalisongur/Monilux/actions/workflows/build.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

![The panel: sliders for three monitors, one card opened for contrast, volume and input](docs/images/panel.gif)

Native C++ and Win32. No .NET, no web view, and nothing running while there is nothing to do:
about 3 MB of memory and no measurable processor time when idle.

## Download

From the [releases page](https://github.com/muhammetalisongur/Monilux/releases):

| File | For |
|---|---|
| `Monilux-x.y.z-setup.exe` | Most people. Installs for you alone, without administrator rights, and can be removed in Windows' settings. |
| `Monilux-x.y.z-portable.zip` | Trying it out, or computers where nothing may be installed. Unpack and start. |

Both are the same program and keep their settings in `%APPDATA%\Monilux`. `SHA256SUMS.txt` on the
same page has the checksums.

Monitors are controlled over DDC/CI. Some need it switched on in their own menu, and some docks
and adapters do not pass it through; those can still be dimmed.

## Features

**Brightness**
- A slider for every monitor and for the built-in panel, one for all, or one for a group of your
  choice; the mouse wheel over the icon; keys of your own.
- Contrast, speaker volume and input, where the monitor offers them.
- Darker than the monitor goes by itself, and dimming for monitors without DDC/CI.
- Different monitors matched by eye, so that the same percent looks equally bright.
- Undo for a change made by mistake.

**By itself**
- A schedule by the sun or the clock, for every day, workdays or the weekend, at once or too slowly
  to notice. It can wait for an hour, or until tomorrow.
- Night light with its warmth, light and dark theme, and a picture or slideshow for each.
- Idle dimming that leaves films, calls and full-screen programs alone.
- The light in the room, where the computer has a sensor.

**Profiles**
- Brightness, contrast, volume, input or off for each monitor, from the panel, a key or a command.
- For a while, with a program, with any game, on battery, or when a set of monitors is attached.

**Comfort**
- Focus mode, presentation mode, a break reminder, and the screen kept on when you need it.
- Chosen monitors off on lock and back on unlock.
- Black screens and a locked keyboard for cleaning them.

Every feature, and every part of the panel and the menu, can be turned off. Monilux works with the
keyboard and with screen readers, in English, Turkish, German, French, Spanish, Portuguese (Brazil),
Russian, Japanese, Chinese (Simplified), Hindi and Arabic.

## Command line

Hands a command to the running Monilux, for scripts and button decks.

```
Monilux.exe --set 40
Monilux.exe --monitor "BenQ" --dim 30
Monilux.exe --profile Film
Monilux.exe --list
```

`--help` lists everything. Exit codes: 0 done, 1 wrong usage, 2 not running, 3 no such monitor
or profile, 4 refused (locked, or the feature is turned off).

## Build

Visual Studio 2026 or its Build Tools, with the C++ workload (it brings CMake).

```
cmake --preset x64
cmake --build --preset release
ctest --preset release
```

The program is `build\Release\Monilux.exe`; it needs no runtime to be installed.
`tools\package.ps1 -Version 1.0.0` makes the installer and the zip; it needs
[NSIS](https://nsis.sourceforge.io). How it all works is in [docs/design.md](docs/design.md).

## Privacy

Monilux collects nothing and goes online only when you ask it to. See the
[privacy policy](docs/privacy.md).

## Code signing policy

How releases are built, approved and signed is in the [code signing policy](docs/code-signing.md).

## License

[MIT](LICENSE)
