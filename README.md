# Monilux

**Brightness and power control for all your monitors, from the Windows notification area.**

[![Build](https://github.com/muhammetalisongur/Monilux/actions/workflows/build.yml/badge.svg)](https://github.com/muhammetalisongur/Monilux/actions/workflows/build.yml)
[![License: GPL v3](https://img.shields.io/badge/license-GPLv3-blue.svg)](LICENSE)

![The panel: sliders for three monitors, one card opened for contrast, volume and input](docs/images/panel.gif)

Monilux is a native C++ and Win32 application for Windows 10 and 11. It needs no .NET runtime or web
view, uses about 4 MB of memory, and is practically idle in the background.

## Download

From the [releases page](https://github.com/muhammetalisongur/Monilux/releases):

| File | For |
|---|---|
| `Monilux-x.y.z-setup.exe` | Recommended. Installs for the current user without administrator rights and can be removed in Windows Settings. |
| `Monilux-x.y.z-portable.zip` | Use without installation. Extract the archive and start the program. |

Both packages contain the same program and store their settings in `%APPDATA%\Monilux`. Checksums are
published in `SHA256SUMS.txt` on the same page. The files are not signed, so Windows may show an
unknown publisher warning.

External monitors are controlled over DDC/CI. Some monitors require DDC/CI to be enabled in their own
menu, and some docks and adapters do not support it. Monilux dims such monitors by software instead.

## Features

**Brightness**
- Separate sliders for each monitor and built-in display, or a shared slider for all or selected monitors.
- Mouse wheel control over the tray icon and custom keyboard shortcuts.
- Contrast and input selection on supported monitors.
- Extra dimming below the monitor's minimum, also for monitors without DDC/CI.
- A minimum and maximum level for each monitor, brightness matching across different monitors, and undo for the last change.

**Sound**
- Speaker volume and mute for each monitor with speakers.
- Sound output moved to a monitor with one click.
- The same sound on all monitors at once, with a shared volume and a volume for each monitor. Off by default.

![The Monitors page: a card for each monitor, brightness matching and sound on all monitors](docs/images/settings-monitors.png)

**Automation**
- A list of times with a brightness each, by the clock or, with a location, by sunrise and sunset.
- Times for every day, workdays or weekends, with gradual transitions.
- Night light through Windows or the colours of the monitors, with automatic light and dark theme.
- Wallpapers for the light and dark theme, also one with a layout of its own for each monitor: Windows pictures, drawn landscapes, skies and waves, gradients, solid colours, your own pictures or a slideshow.
- Accent colour, automatic or manual, and mouse pointer for each theme, with conditions for when the theme may change.
- Idle dimming that respects video playback, calls and full-screen applications.
- Ambient light adjustment on computers with a light sensor.

![The Day and night page: the location and the times with their brightness](docs/images/settings-day.png)

**Profiles**
- Brightness, contrast, volume, input and power state stored for each monitor.
- Applied from the panel, a shortcut or the command line, for a set time or until changed.
- Applied automatically for programs and games, on battery power, or when specific monitors are connected.

**Comfort**
- Focus mode: the screen of the window in use stays bright and the others are dimmed.
- Presentation mode: a bright screen that stays on without reminders, then everything as it was.
- Break reminders with a choice of sounds.
- An option to keep the screen on for a set time, always, or while chosen programs run.
- Selected monitors turn off when the computer is locked and on when it is unlocked.
- Screen cleaning mode with black screens and a locked keyboard.

![The General page: keep the screen on, dim when idle, focus mode, presentation mode and break reminder](docs/images/settings-general.png)

New versions can be installed from within the program. Every feature and every element of the panel and
menu can be disabled individually. Monilux supports keyboard navigation and screen readers, and is
available in English, Turkish, German, French, Spanish, Portuguese (Brazil), Russian, Japanese, Chinese
(Simplified), Hindi and Arabic.

## Memory and processor use

| State | Memory | Processor |
|---|---|---|
| In the background | 3.6 MB | below 0.1 % |
| Panel open | 13.4 MB | below 0.1 % |
| After the panel was closed | 4.9 MB | below 1 % |

Private memory and the share of one processor core, measured on Windows 11 with three monitors on
28 December 2026. In the background Monilux waits for events instead of checking at intervals.
Measure it yourself with `tools\measure.ps1`.

## Command line

Commands are passed to the running instance, for use in scripts and macro keypads.

```
Monilux.exe --set 40
Monilux.exe --monitor "BenQ" --dim 30
Monilux.exe --profile Film
Monilux.exe --list
```

Run `Monilux.exe --help` for the full list. Exit codes: 0 success, 1 invalid usage, 2 not running,
3 monitor or profile not found, 4 refused (computer locked or feature disabled).

## Build

Requires Visual Studio 2026 or its Build Tools with the C++ workload, which includes CMake.

```
cmake --preset x64
cmake --build --preset release
ctest --preset release
```

The resulting program, `build\Release\Monilux.exe`, has no runtime dependencies. To create the installer
and the portable archive, run `tools\package.ps1 -Version 1.0.0`, which requires [NSIS](https://nsis.sourceforge.io).

## Privacy

Monilux does not collect personal data. It connects to the internet only to search for a location at your
request, to check GitHub once a day for a new version (optional), and to download an update when you select
"Update". Sound played on several monitors is not recorded. For details, see the [privacy policy](docs/privacy.md).

## License

Copyright (c) 2026 Muhammet Ali Songur

Monilux is free software under the [GNU General Public License](LICENSE), version 3 or (at your option) any
later version. It comes without any warranty. Version 1.0.0 was released under the MIT License.
