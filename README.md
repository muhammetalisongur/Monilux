# Monilux

Monitor brightness and power for Windows 10 and 11, from the notification area.
Native C++ and Win32: no .NET, no web view, nothing running while there is nothing to do.

## What it does

- A slider for every monitor (DDC/CI) and for the built-in panel, one slider for all, and the
  mouse wheel over the tray icon. Contrast and speaker volume where the monitor offers them.
- Darker than the monitor goes by itself, and dimming for monitors without DDC/CI.
- Back to a monitor's factory values, after showing what will change.
- Every feature, and every part of the panel and the menu, can be turned off.
- Schedule by the sun or the clock, idle dimming, night light and light / dark theme.
- Profiles: per monitor brightness, contrast, volume, input or off; for a while, or while a
  chosen program is in front; from the flyout or a key.
- Focus mode, which keeps only the screen in use bright, and a break reminder.
- Selected monitors off on lock and back on unlock.
- Keyboard and screen reader access; English, Turkish, German, French, Spanish, Portuguese
  (Brazil), Russian, Japanese, Chinese (Simplified), Hindi and Arabic.

Monitors are found at run time. Some need DDC/CI switched on in their own menu, and some
docks and adapters do not pass it through.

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
