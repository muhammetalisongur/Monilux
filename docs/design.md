# Monilux design

Monilux is a small open-source tray application for Windows 10 and 11 that controls
monitor brightness and power and switches brightness, night light and theme by the sun.

- Language: C++20 on the Win32 API. No .NET, WPF, Electron or third-party runtime.
- License: MIT. No code copied from GPL projects.
- Distribution: GitHub Releases, winget, Chocolatey, Microsoft Store (MSI/EXE product).

## 1. Priorities

1. Lowest possible memory and CPU use.
2. No polling. When nothing happens, the process does nothing.
3. Predictable behaviour: never override a user's manual choice between two events.

### Targets

Idle in the tray: at most 6 MB of private memory and no processor time. Window resources
are released when the window closes.

## 2. Architecture

One process, one executable, statically linked CRT (no redistributable).

```
src/
  core/      pure logic, no Win32 UI, unit tested
             (sun times, schedule, settings file, strings, night light blob, VCP parsing)
  platform/  thin wrappers over Windows: DDC/CI, WMI panel, display list, registry,
             session, location, wallpaper, HTTP
  app/       message loop, tray icon, controller, feature wiring
  ui/        flyout, settings window, small widget set drawn with Direct2D
lang/        one file per language
tests/       doctest unit tests for core/ and fakes for platform interfaces
```

`core/` never calls a monitor, the registry or the network. Features that decide
something (what brightness now, which theme now, when is the next event) are functions of
their inputs there; `platform/` only reads inputs and applies results.

### Threads

- **UI thread:** message loop, tray, windows, hooks, timers.
- **Monitor thread:** all DDC/CI and WMI writes. DDC/CI calls block for tens of
  milliseconds, so they never run on the UI thread. It sleeps on a condition variable.
  Requests are coalesced: only the newest value per monitor and feature is kept, so a
  dragged slider cannot build a queue.

### Event sources (instead of polling)

| Need | Source |
|---|---|
| Monitor added, removed, rearranged | `WM_DISPLAYCHANGE` |
| Lock and unlock | `WTSRegisterSessionNotification` |
| Brightness keys | Raw input, HID consumer usages 0x6F / 0x70 |
| Assigned keys | `RegisterHotKey`; a low-level hook only for a key that cannot be registered |
| Laptop panel level changed | `WmiMonitorBrightnessEvent` (asynchronous sink) |
| Next scheduled change or sun event | one timer set to it |
| Clock, time zone, resume from sleep | `WM_TIMECHANGE`, `WM_POWERBROADCAST` (the timer is re-armed) |
| Theme changed | `WM_SETTINGCHANGE` |
| Full-screen app | `SHQueryUserNotificationState` when a change is due; looked at again a minute later while paused |
| Idle dimming | one-shot timer re-armed from `GetLastInputInfo`; raw input only while dimmed |
| Wheel over the tray icon | mouse hook installed while the pointer is over the icon, removed when it leaves |

## 3. Monitors

- The list comes from `QueryDisplayConfig` (active paths only). It gives the friendly
  name, the device path and whether the output is internal. No monitor model or id is
  written in code.
- A monitor is identified by its device path; per-monitor settings are stored under it.
  Two identical monitors get a position suffix in the UI.
- External monitors: DDC/CI through `dxva2`. VCP codes: brightness `0x10`, power `0xD6`
  (1 on, 4 off), input source `0x60`, speaker volume `0x62`, mute `0x8D`.
- Laptop panel: WMI `root\wmi` (`WmiMonitorBrightness*`).
- What a monitor supports is read from its capabilities string once, when it is first
  seen, and cached. A control that is not supported is not shown.
- A monitor that is waking up may miss a request: each call is tried three times, 80 ms
  apart. After unlock the application waits before writing.

## 4. Features

### Flyout and tray
The tray icon's slider knob follows the brightness (the average of all monitors) in steps
of ten; it is white or black by the taskbar theme and shows a sun by day, a crescent by
night. These icons are drawn ahead of time and embedded.

The settings window offers a full sun of our own, drawn from its shape at any size, whose rays grow and
shrink with the brightness while its disc stays the same, and two other icons, the Windows sun and the Windows monitor glyph,
drawn from the installed icon font. The sun has long rays from 50 % up and short ones below,
and stays a sun in dark mode. One switch decides whether the icon moves with the brightness:
the knob glides, the sun turns by one ray, the monitor grows, never while idle. Turned off, the
knob rests where the application icon has it.
The tray menu has Open the panel, Settings, Exit and, when night light follows day and night, Not
tonight.

Monitors are read once at start, so the first open shows real values.

Left click opens the flyout: a card per monitor with its brightness, or one linked slider. A
click on a card opens it: contrast, speaker volume, the inputs that have a name and, where the
monitor supports it, a button that turns it off. One card is open at a time. Saved profiles
are buttons with their names under the cards; the footer turns the screens off, switches the
theme, reads again and links the sliders, with the settings at its far end. The flyout opens in
the corner by the clock, like Quick Settings. The mouse wheel
works on a slider row and on the tray icon. A slider moves immediately; the monitor write follows on the monitor thread.

### Brightness keys
The keys cannot be blocked, and Windows moves its own brightness level itself. It keeps that
level for a laptop screen even while the screen shows nothing, so wherever it exists the
external monitors follow it and match the Windows indicator, and Monilux writes it back when
it changes the levels itself. At 0 % and 100 % no event arrives, so a single delayed read after the key is
released lines them up. Without a panel, Monilux steps the monitors itself and repeats
while the key is held. Events caused by Monilux's own panel writes are ignored.

### Assigned keys
Actions: brightness up, brightness down, monitors off / on. Assigned with "press a key".
While waiting for the key a low-level hook takes every key, so combinations Windows would
handle before any window (emoji, voice typing, screen snip, Copilot) and Print Screen can be
assigned; Alt+Tab and Alt+F4 pass through. Keys that have no virtual key code are read as HID
consumer usages. Keys that stay inside the keyboard or its own software (Fn, backlight) send
Windows nothing and cannot be assigned.

The middle, back and forward buttons and a tilted wheel can be assigned too (the middle button
only with Ctrl, Alt or Win); the two main buttons never. Windows has no hot keys for them, so a
mouse hook exists while such an assignment does, and only then. Keys with no key code are told
apart by scan code. While choosing, the HID collections of makers (usage page 0xFF00 and up),
telephony and system buttons are read as well; a key known only from such a report is stored as a
hash of it. A collection that talks during the first 600 ms is ignored as noise, and an ordinary
key arriving within 200 ms of a report wins.
Win+L cannot be changed or blocked and is rejected with a message.

### Lock
On lock the selected monitors are switched off; on unlock they are switched on again.
While locked no other automatic change writes to a monitor.

### Location
Chosen in one of three ways: from Windows, which first shows its own consent window (on
refusal a notification says so), picked from the results of a city or neighbourhood search
(sent only on the Search button or Enter; the results open as a list), or typed as latitude
and longitude. It can be removed.

### Schedule
One switch, and a list of changes the user adds and removes. Each happens at a moment of
the sun (dawn, sunrise, solar noon, golden hour, sunset start, sunset, dusk, night) or at a
clock time, and holds one level or one per monitor. The morning and the evening can each be
moved by up to three hours. A level is applied once when its entry starts, at once or over
three seconds, so manual changes stay until the next one. Sun entries wait for a location.
An entry is for every day, for workdays (Monday to Friday) or for the weekend; the last one that started
counts, however many days ago. The schedule can wait for an hour, three, until tomorrow or until it is
resumed, from the panel, the menu or the settings; this survives a restart, and what fell due is applied
afterwards.
Times are shown the way Windows shows them, with 12 or 24 hours, and stored as `HH:MM`. They are
local time; a changed clock or time zone is noticed at once.

### Per monitor
Own name, shown or hidden in the flyout, the part of the hardware range that 0-100 % stands
for, contrast, and where the monitor reports them input source, speaker volume and mute.

### Night light
There is no official API. Monilux edits the CloudStore value only when its bytes match the
known structure; otherwise it changes nothing and says so in settings. On at sunset, off
at sunrise, or at the user's own times. "Not tonight" skips the current night. The written
form was compared byte for byte with what Windows 11 (build 26100) itself writes.

Its warmth is a slider that writes the value the settings of Windows write (6500 K to 1200 K), under
the same rule: only when every byte is known.

### Theme and wallpaper
Theme: day and night, always light, always dark, or do not touch (the default). A button in
the flyout switches between light and dark. That button and the tray icon show a moon while
Windows is in dark mode and a sun in light mode, whoever changed it. The system mode is written
and broadcast first, then, two seconds later, the app mode, because writing both at once can
leave the taskbars of other monitors in the old colour. Changes wait until the lock screen is gone.

Wallpaper: Windows default light / dark, two images chosen by the user, a slideshow from a
folder for each theme (run by Windows, with its interval and random order), or do not touch.
The default is **do not touch**. A wallpaper the user picked is never replaced unless the
user chose one of the other options.

### Profiles
Named sets (Work, Film, Game to start with). For each monitor a profile leaves it, sets
brightness, contrast, volume and input, or switches it off; at least one screen always stays
on. Night light and theme are optional. A profile can last until changed or for 15 to 120
minutes, after which what was there comes back, and can be tied to programs: it applies while
one of them is in front. The taskbar, Start and the task switcher do not count as leaving. Only what a
temporary profile changed comes back after it, also when Monilux or Windows is closed.
Automatic changes pause while a full-screen application is in front (can be turned off).

Brought up by a program, a profile can keep to the screen the program is on (clones included).
A window dragged to another screen gives the first one its values back.

A profile can belong to a set of monitors, the ones attached when it was chosen. Eight seconds after
Windows reports a change the set is compared with the last one, also at start; if it is another one and
has a profile, that is applied once, as if chosen by hand. Screens that are only dark or switched off by
Monilux do not count as unplugged.

### Focus mode and breaks
Focus mode keeps the screen with the window in front bright and dims the others; it follows
foreground changes reported by Windows. The break reminder is one timer and one notification,
skipped after five minutes away and during a full screen. Both are off by default.

### Presentation mode
Raises what is darker than the chosen level, keeps the screens on, and holds back the schedule, automatic
profiles, idle dimming and the break reminder. At the end every monitor goes back to what it had, unless
it was changed by hand meanwhile. It ends with Monilux, and focus mode ends it.

### Cleaning the screens
Black windows over every screen and a keyboard hook that swallows key presses, for 30 seconds to two
minutes. A button on the main screen ends it. The hook exists only then; without the timer that ends it
there is no hook. Windows keeps Ctrl+Alt+Del and Win+L.

### Undo
What the sliders, the wheel or the keys changed can be taken back with a button in the panel or Ctrl+Z.

### Order of the monitors
A card of the panel is taken by its name and carried up or down; the others make room. Ctrl with the
arrow keys does the same. An open card moves with all that is under it, a group with its monitors.
Until then the monitors are listed from left to right as they stand. The Monitors page has the same order
as a list to drag, and a switch for dragging in the panel.

### Games
One profile can be chosen for every game. A program counts as one when it lies in the folder of a game
store, when Windows has recorded it as a game, or when it owns the screen; a film in a browser does
not. It comes up when the game's window comes to the front and gives everything back afterwards. A
profile that names the program itself comes first.

### Monitors that move together
Chosen monitors share one card in the panel; the others keep their own. The chain in the header of
a card marks the first one and joins the second; on the shared card it parts them. The slider gives
all of them the same percent, and the arrow shows each of them below it. The wheel, the keys, the schedule and
profiles are not affected.

### Matching the monitors
Equal percents of different monitors are not equally bright. The user moves the sliders until they
look alike and says so once: those levels become one common percent (that of the built-in panel if
there is one, else the mean). From that point each monitor has a straight line to its own lowest and
highest level, so the whole range stays in use and only the far ends differ.

### Keeping the screen on
For a while, for good, or not at all, from the General page and the tray menu; it survives a restart
and rests while the computer is locked. Meanwhile idle dimming waits too. Under a full-screen
application the display timer of Windows can be started over: Windows tells how long it is, and one
timer looks shortly before its end. Screens that are already dark are never woken.
Chosen programs keep it on for as long as they run: one is noticed when its window comes to the
front, and Windows reports when its process ends.

### Idle dimming
Off by default. After the chosen minutes without input the screens go down to the chosen
level and come back on the first key or movement. Not while a full-screen application or
something that keeps the display on (a video, a call) is running.
The levels go down over three seconds, or at once. Later the screens can go off:
monitors that can are turned off over DDC/CI, the others go to 0 % behind a black window. The button
that turns the screens off does the same on computers with modern standby, which would go to sleep
if Windows did it; elsewhere it asks Windows.

### Assigning keys
An assigned key is shown as a chip whose cross takes it away; Delete on the row does the same.
A key has one job: given to another row it moves there, and the row says what it did before.
Besides the fixed actions the user can add shortcuts of up to eight steps: brightness, contrast,
volume, input, off / on, night light, theme, a profile, or any VCP code. A press does all steps, or
the next one each time. VCP codes stay locked until the user accepts a warning. The levels appear for 1.8 seconds after such a key, without taking the focus
and never over a full-screen program; this can be turned off.

### Switching a monitor off
The monitor's capabilities decide what is offered. Without VCP `0xD6` there is no off option at all;
"full off" (value 5) appears only if the monitor lists it, otherwise sleep (4) or the nearest value
it has is used. Some monitors do not wake from full off, so it can be tried first: Monilux switches
it off, back on after some seconds, and returns to sleep if it did not answer.

### Features
Every part of Monilux can be turned off on the Features page: schedule, theme, wallpaper, night
light, profiles, shortcuts, turning monitors off, extra dimming, contrast, volume, input, light sensor, battery, command line. Those the computer cannot use are not listed. What is off leaves the
settings, the flyout, the tray menu and the list of key actions, lets go of what it holds and does
nothing in the background; its settings are kept. The parts of the flyout and of the tray menu
have switches of their own, shown while the feature they belong to is on. `core/features` lists
them all; the settings file has them under `[features]`, on unless it says 0.

### Extra dimming
Brightness goes on below 0 %: a black see-through layer over the picture, at most 80 % opaque so
that the way back can be seen. The wheel, the assigned keys and a slider per monitor reach it; any
brightness above 0 % takes it away, and so does the end of Monilux. Clicks pass through, captures
leave it out. The layers and the event hook that keeps them on top exist only while a monitor is
darkened; the Start menu, the mouse pointer and exclusive full-screen programs stay as they are.
A monitor that never answered over DDC/CI is listed too, and the layer is its brightness. One that
has answered before is only asleep or off, and is not. Screens that are clones share a layer.

Brightness and dimming are one scale, -100 .. 100 (`core/shade`). The schedule, its gradual
change, profiles, keys and the command line all move on it; a dimming value counts only at 0 %.

### Light in the room and battery
`platform/light_sensor` gets events from the Windows light sensor (at most one in two seconds),
`core/ambient` turns lux into a level along a logarithm between two chosen ends. A level is set
when it differs by 8 points from the last one and the light has stayed for 1.5 s, so a change by
hand holds until the light really changes. It drives external monitors only and excludes the
schedule: turning one on turns the other off. The row exists only where there is a sensor.

On battery a chosen profile is held and given back when plugged in. A program's profile goes
over it; a profile chosen by hand ends it. Source: `WM_POWERBROADCAST`.

### Command line
A start with arguments parses them (`core/command`), sends them by `WM_COPYDATA` to the running
Monilux, which parses them again (4 KB at most), looks everything up before doing anything, and
answers with a text and the exit code.

### Settings to a file and back
The file is `settings.ini` without what only counts here. Read back, monitors that are not
connected hand their settings to connected ones of the same model; the consent to VCP codes is
never taken from a file. The question shows what changes, and the old file stays as a backup.

### Diagnostics
For a problem report a text file can be saved: the Windows version, what every monitor answers
(with its DDC/CI capabilities), the settings and, if recording is on, the last 1000 events. Events
are DDC/CI reads and writes with their errors, display changes, locking, schedule and profiles;
they stay in memory (`core/event_log`) and are forgotten when recording is turned off or Monilux
ends. Location, own names, programs and paths are left out of the file, and nothing sends it.

### Factory values
A monitor's card has a button that gives its factory values back. VCP 0x05 (brightness and
contrast only) is preferred; a monitor that only has 0x04 resets everything, and the question says
so. A window shows every value now and after. A monitor cannot be asked for its factory values, so
they are read after the first reset of a model, kept under `[factory:<model>]` and shown from then
on. The values before can be brought back until Monilux ends.

### Settings pages
What is used daily comes first and the rest sits in closed sections with a one-line summary. A
question is asked only when its answer matters: the location when something follows the sun, the
level of the other screens while focus mode is on. "Which one is it?" shows every monitor its name.
The schedule can be paused, from its page or the tray menu, until resumed or the next start.

### Keys and wheel
The step of the wheel and of assigned keys is 1 to 25 percent. The wheel over the tray icon
can be turned off or reversed. The off key either switches the chosen monitors off over
DDC/CI or asks Windows to turn all screens off.

### Welcome
On the first start a window shows a close-up of the tray corner: the icon is taken out of the
hidden ones, the wheel is turned over it and its slider window is opened, in four steps that
can be gone back and forth through. It plays twice and only while the window is in front; after
that no timer runs, and every resource of the window is released when it closes.

### Updates and reset
Looking for a newer release asks the GitHub releases API, on request or, if turned on, once
a day. It only offers a link: nothing is downloaded or run. Resetting asks in a window that
lists what will change, and keeps the old settings file as `settings.bak.ini`.

## 5. User interface

- Flyout and settings are drawn with Direct2D and DirectWrite using a **software** render
  target, so no graphics driver is loaded into the process. Everything is released when
  the window closes.
- Windows 11: rounded corners, Mica behind the settings window, Acrylic behind the flyout,
  through `DwmSetWindowAttribute`. Windows 10 gets a solid background.
- Light and dark follow the system.
- Text and number fields are drawn by Monilux (the backdrop does not mix with native edit
  controls): selection, clipboard and caret included. Number fields drop anything else
  while typing and pasting, with a short message.
- A page shows only what belongs to the chosen option.
- Every topic is a card with an icon, a name and a one-line summary: a monitor, a scheduled
  time, a profile, a shortcut. A click anywhere on it opens its settings underneath, and closes
  the card that was open before.
- The options of a choice open under its row as tiles, as many beside each other as fit.
- Times are picked from an hour and a minute column that opens over the page, like the results
  of a place search.
- Scrollbars of the page and of a list can be dragged; with the pointer on them they widen and
  show arrows that repeat while held.
- The settings window can be resized and maximised. Below 700 DIPs the menu shows icons only;
  in a wide window the rows keep a readable width and are centred.
- Right-to-left languages mirror the layout.
- Accessibility: every custom control is reachable by keyboard, and the settings window and
  the flyout are exposed to screen readers through UI Automation.

### Motion

The flyout slides out from behind the taskbar with the timing measured on Quick Settings: 250 ms
`cubic-bezier(0,0,0,1)` in, 167 ms `cubic-bezier(1,0,1,1)` out. Monilux draws this itself, so it is
the same on Windows 10. The contents are drawn once and only copied while it moves. Where another
monitor lies beyond the taskbar, the window grows from the edge instead.

A settings page comes in row by row, cards grow and
shrink while the ones below glide along, the chosen segment and sliders glide to a changed value, controls react to the pointer
and the refresh icon turns while monitors are read. All of it is off when Windows
"Animation effects" is off, and the backdrop is solid when "Transparency effects" is off.
A frame timer exists only while something moves. Every later window follows the same rules.

## 6. Settings and logging

- `%APPDATA%\Monilux\settings.ini`, UTF-8, written to a temporary file and renamed. An
  unreadable file is kept as `settings.bad.ini` and defaults are used.
- Start with Windows: `HKCU\...\Run`.
- No log file is written by itself; see Diagnostics.

## 7. Languages

en, tr, zh-Hans, hi, es, ar, pt-BR, fr, ru, de, ja. Each is one UTF-8 file
`lang/<tag>.ini`, embedded as a resource; the build picks up every file in the folder, so
adding a language means adding one file. Missing keys fall back to English. The first run
follows the Windows display language. A test checks that every file has the same keys and
placeholders as English.

## 8. Distribution

GitHub Releases (installer and portable zip with SHA-256 sums), winget, Chocolatey and the
Microsoft Store. The installer (`installer/monilux.nsi`, NSIS) installs for the current user, silently on
request, and has an uninstaller.

## 9. Privacy

Monilux collects nothing. It uses the network only when asked: the city search sends what
is typed in that field to a Photon server (photon.komoot.io by default, changeable in the
settings file as `search_server` under `[location]`), and the update check, off unless
turned on or pressed, asks GitHub for the latest release. Location is read from Windows
only after its consent window allows it, and stays in the settings file.
## 10. Testing

- Unit tests (doctest) for everything in `core/`. The test executable does not link
  `platform/`, so automated tests cannot write to a monitor, the registry, the wallpaper or
  the network.
- Changes to monitor control are also checked on real hardware by reading values back.
