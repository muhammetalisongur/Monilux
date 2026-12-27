# Monilux

Monitor brightness and power for Windows 10 and 11, from the notification area.
Native C++ and Win32: no .NET, no web view, nothing running while there is nothing to do.

## What it does

- A slider for every monitor (DDC/CI) and for the built-in panel, one slider for all, and the
  mouse wheel over the tray icon. Contrast and speaker volume where the monitor offers them.
- Darker than the monitor goes by itself, and dimming for monitors without DDC/CI.
- Back to a monitor's factory values, after showing what will change.
- Every feature, and every part of the panel and the menu, can be turned off.
- Schedule by the sun or the clock, or the light in the room where the computer has a sensor;
  idle dimming, night light with its warmth, and light / dark theme
  with a picture or a slideshow for each.
- Profiles: per monitor brightness, contrast, volume, input or off; for a while, or while a
  chosen program is in front (all screens, or only the one it is on), or on battery; from the
  flyout or a key.
- Inputs with names of your own, settings to a file and back, a command line, and a
  diagnostic file for problem reports.
- Changes of the schedule spread over up to an hour, too slow to notice.
- A profile that comes up with any game and leaves with it.
- A profile that is applied when its set of monitors is attached.
- Undo for a brightness that was changed by mistake, also with Ctrl+Z.
- Times of the schedule for every day, for workdays or for the weekend.
- Black screens and a locked keyboard for cleaning them.
- Presentation mode: bright screens that stay on, no reminders, everything back afterwards.
- The schedule can wait for an hour, for three or until tomorrow and goes on by itself.
- The cards of the panel in your own order: drag them, or Ctrl with the arrow keys.
- Chosen monitors under one slider while the others keep their own.
- Different monitors matched by eye, so that the same percent looks equally bright.
- The screen kept on for a while, always, while a chosen program runs or something is in full screen.
- Focus mode, which keeps only the screen in use bright, and a break reminder.
- Selected monitors off on lock and back on unlock.
- Keyboard and screen reader access; English, Turkish, German, French, Spanish, Portuguese
  (Brazil), Russian, Japanese, Chinese (Simplified), Hindi and Arabic.

Monitors are found at run time. Some need DDC/CI switched on in their own menu, and some
docks and adapters do not pass it through.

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

Visual Studio Build Tools 2026 with the C++ workload (it brings CMake).

```
cmake --preset x64
cmake --build --preset release
ctest --preset release
```

The program is `build\Release\Monilux.exe`; it needs no runtime to be installed. The installer
is built with NSIS: `makensis /DVERSION=0.1.0 installer\monilux.nsi`.

## Privacy

Monilux collects nothing. It uses the network only when asked: the city search sends what is
typed to a [Photon](https://photon.komoot.io) server (map data © OpenStreetMap contributors),
and the update check, off unless turned on or pressed, asks GitHub for the latest release.

Settings are in `%APPDATA%\Monilux\settings.ini`.

## License

[MIT](LICENSE)
