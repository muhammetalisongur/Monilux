<p align="center"><img src="docs/images/icon.png" width="96" alt=""></p>
<h1 align="center">Monilux</h1>
<p align="center"><strong>Brightness and power for all your monitors, from the Windows notification area.</strong></p>
<p align="center">
<a href="https://github.com/muhammetalisongur/Monilux/releases/latest"><img src="https://img.shields.io/github/v/release/muhammetalisongur/Monilux?label=download&color=ff9234" alt="Download the latest release"></a>
<a href="https://github.com/muhammetalisongur/Monilux/actions/workflows/build.yml"><img src="https://github.com/muhammetalisongur/Monilux/actions/workflows/build.yml/badge.svg" alt="Build"></a>
<a href="LICENSE"><img src="https://img.shields.io/badge/license-GPLv3-blue.svg" alt="License: GPL v3"></a>
</p>
<p align="center"><a href="https://muhammetalisongur.github.io/Monilux/"><strong>Website, with a panel to try</strong></a></p>

<p align="center"><img src="docs/images/panel.gif" alt="The panel: sliders for three monitors, one card opened for contrast, volume and input"></p>

Monilux is a native C++ and Win32 application for Windows 10 and 11. It needs no .NET runtime or web
view, uses less than 4 MB of memory in the background and waits for events instead of checking at intervals.

## Download

From the [latest release](https://github.com/muhammetalisongur/Monilux/releases/latest):

| File | For |
|---|---|
| `Monilux-x.y.z-setup.exe` | Recommended. Installs for the current user without administrator rights and can be removed in Windows Settings. |
| `Monilux-x.y.z-portable.zip` | Use without installation. Extract the archive and start the program. |

Or from the [Microsoft Store](https://apps.microsoft.com/detail/9NMLFW6JJ0Q7), which keeps it up to date.

Or from [WinGet](https://learn.microsoft.com/windows/package-manager/winget/) or [Chocolatey](https://community.chocolatey.org/packages/monilux), which install the same setup:

```
winget install Monilux
```

```
choco install monilux
```

Both files contain the same program and store their settings in `%APPDATA%\Monilux`. Checksums are
in `SHA256SUMS.txt` on the same page.

External monitors are controlled over DDC/CI. Some need it enabled in their own menu, and some docks and
adapters do not support it. Monilux dims such monitors by software instead.

## Features

### Monitors

- A slider for each monitor and built-in display, or a shared one for all or selected monitors.
- Contrast, speaker volume, mute and input source on monitors that support them.
- Extra dimming below the monitor's minimum, also for monitors without DDC/CI.
- A minimum and maximum level for each monitor, brightness matching between different monitors, and undo for the last change.
- Sound output moved to a monitor with one click, or played on all monitors at once.

![The Monitors page with one monitor opened: brightness, extra dimming, contrast, speaker volume and input source](docs/images/settings-monitors.png)

### Day and night

- A list of times with a brightness each, by the clock or by sunrise and sunset, for every day, workdays or weekends, with gradual transitions.
- Night light through Windows or the colours of the monitors: switched by hand or at the times you set.
- Automatic light and dark theme, each with its own wallpaper, accent colour and mouse pointer, and conditions for when it may change.
- Ambient light adjustment on computers with a light sensor.

![The Day and night page: the times with their brightness, the night light and the theme](docs/images/settings-day.png)

### Profiles

- Brightness, contrast, volume, input, power state, night light and theme under one name.
- Applied from the panel, with a key or from the command line, for a set time or until changed.
- Applied automatically for programs and games, on battery power, or when specific monitors are connected.

![The Profiles page with one profile opened: its brightness for each monitor, night light and duration](docs/images/settings-profiles.png)

### Keys

- Keys of your own for brightness, power, focus mode, profiles, night light and theme, or for several actions at once.
- Choose which monitors the power key turns off, and the step of the keys and of the mouse wheel.
- The brightness keys of the keyboard work for external monitors, and the mouse wheel works over the tray icon.

![The Keys page: shortcuts for brightness and power, with the monitors the power key turns off](docs/images/settings-keys.png)

### Comfort

- Focus mode: the screen of the window in use stays bright and the others are dimmed.
- Presentation mode: a bright screen that stays on without reminders, then everything as it was.
- Idle dimming that respects video playback, calls and full-screen applications.
- Break reminders with a choice of sounds.
- An option to keep the screen on for a set time, always, or while chosen programs run.
- Selected monitors turn off when the computer is locked and on when it is unlocked.
- Screen cleaning mode with black screens and a locked keyboard.

![The General page: tray icon, comfort features, and export, import and reset of the settings](docs/images/settings-general.png)

### Only what you use

Every feature, and every element of the panel and the menu, can be turned off by itself. What is off is
hidden and does not run in the background.

![The Features page: the parts of the panel, the menu and each page, with how many of them are on](docs/images/settings-features.png)

Monilux supports keyboard navigation and screen readers, updates itself from within the program, and is
available in English, Turkish, German, French, Spanish, Portuguese (Brazil), Russian, Japanese, Chinese
(Simplified), Hindi and Arabic.

## Memory and processor use

| State | Memory | Processor |
|---|---|---|
| In the background | 3.2 MB | below 0.1 % |
| Panel open | 10.3 MB | below 0.1 % |
| After the panel was closed | 4.5 MB | below 0.1 % |

Private memory and the share of one processor core, measured on Windows 11 with three monitors on
29 December 2026. Measure it yourself with `tools\measure.ps1`.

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
and the portable archive, run `tools\package.ps1 -Version 1.0.2`, which requires [NSIS](https://nsis.sourceforge.io).

## Privacy

Monilux does not collect personal data. It connects to the internet only to search for a location at your
request, to check GitHub once a day for a new version (optional), and to download an update when you select
"Update". Sound played on several monitors is not recorded. For details, see the [privacy policy](docs/privacy.md).

## Contributing and support

Bug reports, ideas and translations are welcome: see [CONTRIBUTING.md](CONTRIBUTING.md). Report security
problems as described in [SECURITY.md](SECURITY.md). If Monilux is useful to you, you can
[sponsor it](https://github.com/sponsors/muhammetalisongur).

## License

Copyright (c) 2026 Muhammet Ali Songur

Monilux is free software under the [GNU General Public License](LICENSE), version 3 or (at your option) any
later version. It comes without any warranty.
