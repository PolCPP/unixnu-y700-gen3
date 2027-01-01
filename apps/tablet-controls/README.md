# Tablet Controls

One icon in the menu bar and one panel for the tablet's own switches, instead of an icon and a login item for each small app. Large tiles of glass for a finger, light and dark.

| Tile | What it does | Shown when |
|---|---|---|
| Rotation, Turn left, Turn right | locks the picture, turns it by hand | the display can be turned; the lock needs `kern.tb321fu_motion` |
| Keyboard, Automatic | shows or hides the touch keyboard; its settings behind the arrow | Touch Keyboard was installed |
| Charging | limit and passthrough, in words | `kern.tb321fu_charge` is there |
| Full speed | the graphics at full speed for two minutes, with the time left | `kern.tb321fu_full` is there |
| Lock now | locks with the PIN; set or change the PIN behind the arrow | PIN Lock's service answers |
| Cover | sleep when the cover closes, wake when it opens | `kern.tb321fu_cover` is there and whoever is logged in may set it |
| Ray tracing | chooses the apps that get it | the graphics driver knows the list `NativeMetalRayTracingApps` |
| Plugins | the page with the plugins, see below | a plugin is installed |

At the top: charge, the watts the tablet uses, the battery's temperature. They are read only while the panel is open. All switches may be set by whoever is logged in; nothing here needs root.

Without the menu bar (an app in full screen) a small handle at the right edge opens the panel: tap it or pull it inwards; up and down moves it. "More" can keep it there always.
Upright there is a menu bar, but the camera in its middle and the system's own icons leave no room, and macOS puts all other icons behind its "«". So upright a button with the icon's symbol stands at the right edge instead; it can be moved like the handle.
It never lies over the keyboard's own handle: when both want the same place, ours goes just above or below it, also when the keyboard's is dragged there.
Opening the app Tablet Controls shows the panel too.

The panel lies over the touch keyboard, with its full height; it needs no typing. The keyboard reacts to taps outside its frame, also to those on the panel, so when the panel closes it is put back as it was.
The choices for charging and the cover are kept and written again at login, because the kernel forgets them at a restart.

## Its look

Liquid Glass, the system's own and nothing painted over it. Each tile is a piece of glass over the desktop, with no plate behind it (`glassEffect` in one `GlassEffectContainer`). A page is one sheet of glass (`NSGlassEffectView`) with plain rows and the system's switches and sliders on it, because glass must not lie on glass.
- macOS draws Liquid Glass whole, with the bent edge, its light, its shadow and its colours, only in the window that has the focus; in every other it is flat and grey. So the panel takes the focus while it is open. The app below stays in front and gets the focus back when the panel closes. Escape closes it too. Should that ever trouble something: `defaults write local.tablet-controls Focus -bool false`, and the glass is flat.
- What is on has a coloured round symbol; the glass itself is not coloured. Under a finger a tile grows a little and changes its shade. A tile's glass grows into its page and shrinks back, not with Reduce Motion.
- The words stand on the glass without a veil. Over a very restless desktop they stand out less than on a plate, as everywhere in macOS. `./build.sh shots` measures the contrast and prints the worst place. Reduce Transparency and Increase Contrast change the glass by themselves, as in the rest of macOS.
- The solid look, one plate and no glass: `defaults write local.tablet-controls Look solid`, back with `defaults delete local.tablet-controls Look`. It counts when the panel is opened the next time. Only the handle: `defaults write local.tablet-controls HandleSolid -bool true`; the handle changes when the panel was opened and closed once.
- The PIN window is an ordinary window of macOS.
- The glass is there only while the panel is open, except for the handle's 8 by 72 points, which never has the focus and so is always the quiet kind. A new reading at the top draws only that line.
- The panel is built once, a few seconds after login, and kept: about 30 MB, off the screen, nothing runs. Each page keeps its own view, so a page change only shows another one and changes the size of one piece of glass. Opening shows the last readings; the new ones come right after the first picture.
  For that every page is on the screen once for a moment, nearly invisible (1 %) and without taking taps; again two seconds after the screen was turned or its colours changed.
- Glass does not fade in: the tablet managed only every second picture then. The panel is there whole, in one picture. The solid look fades (0.15 s, not with Reduce Motion). Another way: `defaults write local.tablet-controls Opening slide` (or `fade`, `still`).

### Preview and measuring, without installing

Both work from the unpacked package, beside anything that is installed. They show made-up readings, switch and write nothing, and need no permission and no launchd job. `P="kit/Tablet Controls.app/Contents/MacOS/tablet-controls"`
- `"$P" --preview --seconds 20 --dark --glass --page tiles` shows it over the desktop and ends. Also `--light`, `--solid`, `--opening still` (or `slide`, `fade`); pages: tiles, busy, trouble, keyboard, pin, charging, ray-tracing, plugins, plugin, more, pin-window, handle, button, glass. `--pattern` puts lines and colours behind it. The close button or a tap beside the card ends it at once.
- `"$P" --preview --page glass` shows Apple's plain `NSGlassEffectView` beside this app's glass over the same pattern. Both alike but unlike a Mac: that is the graphics driver, not this app. `./build.sh shots` draws the same picture on a Mac: `out/shots/glass/glass-check-light.png` and `-dark.png`.
- `"$P" --compare` shows glass and solid in turn for about a minute (opening in each of the three ways, page changes, a new reading, something moving behind the panel and behind the handle) and prints late pictures and waiting times from the display driver's record `debug.tb321fu_frames`, then the memory of a kept panel and its work at rest. Nobody should touch the tablet meanwhile.

## How it is made

The panel is one program; turning and charging run in it. The keyboard, PIN Lock's agent and plugins stay **programs of their own**, unchanged, hidden, as launchd jobs that the panel registers at login
(`Parts` in `~/Library/Application Support/Tablet Controls`). Why not one program for all:
- When the panel crashes, the keyboard stays. launchd brings back whichever part ends.
- macOS ties Accessibility and Input Monitoring to a program's code hash. The panel needs neither, so a new panel asks for nothing. Only a new keyboard program does.
- launchd knows a label only once, so no part can run twice.

There is one icon in the menu bar, the panel's. Turn Screen's two are gone with it. The keyboard's is hidden by the setting that macOS keeps for icons one does not want: AppKit reads `NSStatusItem VisibleCC Item-0` when a program
makes its first icon, and writes it only when the program itself shows or hides that icon, which the keyboard never does. The panel looks at the setting before each start of the keyboard, `--check` after it.

| Old icon | Its menu | Now |
|---|---|---|
| Rotation lock | a tap: lock or unlock; Lock Rotation | tile Rotation |
| | Turn Left, Turn Right | tiles Turn left, Turn right |
| Charging | the line with the state | tile Charging, and the top of its page |
| | Passthrough | page of Charging |
| | Charge limit off, 80, 90 %, or another that is set; the note about System Settings' limit | page of Charging |
| Keyboard | Show or Hide keyboard | tile Keyboard |
| | Docked, Floating, Split; Comfortable, Pro | page of Keyboard |
| | Show when a text field is tapped | tile Automatic, and the page of Keyboard |
| | Stay away while a keyboard is connected, Handle at the edge, Word suggestions, Key clicks | page of Keyboard |
| | Allow it to type… | page of Keyboard, "It types nothing? Allow it…" |
| | Quit | page of Keyboard, "Quit until the next login"; also Restart and, after quitting, Start |

The panel talks to it with the notification `org.unixnu.opdkbd.Command`, which it always listened to.
The PIN window is a program of its own that ends when closed. PIN and password go to PIN Lock's root helper, nowhere else. PIN Lock.app stays in /Applications: its helper lets only that program switch the PIN off.
Turn Screen's button for Control Center is not taken over; it never started on this tablet.

## Install and undo

Build with `./build.sh`, unpack `out/tablet-controls.tgz` on the tablet, run `./install.sh` there, not as root and with the screen unlocked. The old agents and settings are kept in `Before`; a step that fails puts everything back by itself.
Touch Keyboard stays in /Applications and is only hidden there: the same program in the same place, so nothing about its permission changes. `./install.sh move` puts it into Application Support instead, checks its permission there and goes back when it is missing.
Since 2026-12-31 the keyboard says how it is when asked: the word `dump`, see `own/State.swift` and `state.js` in `apps/touch-keyboard`. An older one answers nothing, so the panel does not ask: whether it is shown the panel reads from its window; whether it may type `install.sh` reads from the log it writes when it is started with `TOUCH_KEYBOARD_LOG` set, for that one start only.
`./install.sh` again with a newer package changes only the panel; the keyboard and plugins go on running. Way back: `~/Library/Application Support/Tablet Controls/undo.sh`; it also brings back the settings of the day of the installation. Plugins that were installed later are stopped and kept.
`test/scripts.sh` tries both scripts in made-up homes, `test/scripts.sh each` also lets every single order in them fail once (some minutes).
`tablet-controls --look` (in the app's `Contents/MacOS`) prints what the panel finds and changes nothing.

## Plugins

A plugin is a program of its own that the panel can start, stop and set. The panel loads no code of it, knows none by name, and none needs root. This package contains none; `addons/touchpad` and `addons/core-calls` are two, each installed by itself.
"Plugins" (behind "…", and as a tile when there is one) lists them: what each does, a switch, whether it runs and has its permissions, its own page with settings, and Remove. Switched off, a plugin does not run and does not start at login.
"Show as a tile on the main page" is on the plugin's page, off at first.

A plugin is a folder in `~/Library/Application Support/Tablet Controls/Add-ons`, its name is the plugin's. Two files:

`agent.plist`, an ordinary launchd job: `Label`, `ProgramArguments` with the program's full path, `RunAtLoad`. The program lies in the same folder or anywhere else.

`tile.plist`, what the panel shows:

| Key | |
|---|---|
| `Title` | the name, up to 24 letters |
| `Line` | one sentence: what it does, up to 160 letters |
| `Symbol` | the name of an SF Symbol |
| `Domain` | the program's preferences, where the panel writes its settings |
| `Permissions` | optional: a list of macOS' own names, `Accessibility`, `Input Monitoring`, `Screen Recording`, `Full Disk Access`, `Camera`, `Microphone`, `Bluetooth`, `Location`, `Automation` |
| `Settings` | optional, up to 12, each with `Key`, `Title` and `Usual`. Is `Usual` yes or no, it is a switch. A number also has `Least`, `Most` and `Step` |

```xml
<dict>
  <key>Title</key><string>Reading lamp</string>
  <key>Line</key><string>Switches the lamp beside the tablet when it gets dark.</string>
  <key>Symbol</key><string>lamp.desk</string>
  <key>Domain</key><string>org.example.lamp</string>
  <key>Permissions</key><array><string>Bluetooth</string></array>
  <key>Settings</key><array>
    <dict><key>Key</key><string>warm</string><key>Title</key><string>Warm light</string><key>Usual</key><true/></dict>
  </array>
</dict>
```

- Permissions: only the program itself can ask macOS for them and see them. When it starts it writes a line with `<name> yes` or `<name> no` for each, as `started; Bluetooth yes`, to the file named by `StandardOutPath` in `agent.plist`. The last one counts; without it the panel says "Not known".
- Settings: the program reads them from its own preferences (`UserDefaults`) and should look again now and then, or at each use.
- Remove stops the program and moves the folder to `Removed` beside `Add-ons`; an app outside the folder goes along only when its bundle identifier is the job's `Label`. Nothing is deleted.
- An installer copies the two files (and the program), then `launchctl bootstrap gui/$(id -u) .../agent.plist`. From the next login on, the panel starts it. `tablet-controls --look` says when it does not understand a plugin's files.

## Licence

BSD-2-Clause-Patent, see `LICENSE`. The keyboard's words and the PIN's rules come from the OPPO Pad Mini project's programs. No artwork of Apple's: symbols come from the system, the icon is drawn by `test/icon.swift`.
