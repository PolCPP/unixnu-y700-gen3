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
| add-ons | see below | the add-on is installed |

At the top: charge, the watts the tablet uses, the battery's temperature. They are read only while the panel is open. All switches may be set by whoever is logged in; nothing here needs root.

Without the menu bar (an app in full screen) a small handle at the right edge opens the panel: tap it or pull it inwards; up and down moves it. "More" can keep it there always.
It never lies over the keyboard's own handle: when both want the same place, ours goes just above or below it, also when the keyboard's is dragged there.
Opening the app Tablet Controls shows the panel too.

The panel lies over the touch keyboard, with its full height; it needs no typing. The keyboard reacts to taps outside its frame, also to those on the panel, so when the panel closes it is put back as it was.
The choices for charging and the cover are kept and written again at login, because the kernel forgets them at a restart.

## Its look

Liquid Glass, made by the system (`glassEffect` in a `GlassEffectContainer`, `NSGlassEffectView` for the handle). Each tile is a piece of glass over the desktop, with no plate behind it; a settings page and the PIN window are one sheet of glass with plain rows on it, because glass must not lie on glass.
- What is switched on is blue, charging green. The system takes the colour out of tinted glass in windows that never get the focus, as this one, so the colour is a translucent ground inside the glass.
- A thin veil in the glass keeps the words readable over any desktop. `./build.sh shots` measures the contrast and prints the worst place.
- With Reduce Transparency, Increase Contrast or Reduce Motion the panel has its solid look: one plate, no glass.
- The solid look always: `defaults write local.tablet-controls Look solid`, back with `defaults delete local.tablet-controls Look`. It counts when the panel is opened the next time. Only the handle: `defaults write local.tablet-controls HandleSolid -bool true`; the handle changes when the panel was opened and closed once.
- The glass is there only while the panel is open, except for the handle's 8 by 72 points. A new reading at the top draws only that line.
- The panel is built once, a few seconds after login, and kept: about 20 MB, off the screen, nothing runs. Each page keeps its own view, so a page change only shows another one. Opening shows the last readings; the new ones come right after the first picture.
  For that every page is on the screen once for a moment, nearly invisible (1 %) and without taking taps; again two seconds after the screen was turned or its colours changed.
- Glass does not fade in: the tablet managed only every second picture then. The panel is there whole, in one picture. The solid look fades (0.15 s, not with Reduce Motion). Another way: `defaults write local.tablet-controls Opening slide` (or `fade`, `still`).

### Preview and measuring, without installing

Both work from the unpacked package, beside anything that is installed. They show made-up readings, switch and write nothing, and need no permission and no launchd job. `P="kit/Tablet Controls.app/Contents/MacOS/tablet-controls"`
- `"$P" --preview --seconds 20 --dark --glass --page tiles` shows it over the desktop and ends. Also `--light`, `--solid`, `--opening still` (or `slide`, `fade`); pages: tiles, busy, trouble, keyboard, pin, charging, ray-tracing, touchpad, more, pin-window, handle. The close button or a tap beside the card ends it at once.
- `"$P" --compare` shows glass and solid in turn for about a minute (opening in each of the three ways, page changes, a new reading, something moving behind the panel and behind the handle) and prints late pictures and waiting times from the display driver's record `debug.tb321fu_frames`, then the memory of a kept panel and its work at rest. Nobody should touch the tablet meanwhile.

## How it is made

The panel is one program; turning and charging run in it. The keyboard, PIN Lock's agent and add-ons stay **programs of their own**, unchanged, hidden, as launchd jobs that the panel registers at login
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
Touch Keyboard and Touchpad Helper stay in /Applications and are only hidden there: the same programs in the same places, so nothing about their permissions changes. `./install.sh move` puts them into Application Support instead, checks their permissions there and goes back when one is missing.
The keyboard answers no questions. Whether it is shown the panel reads from its window; whether it may type `install.sh` reads from the log it writes when it is started with `TOUCH_KEYBOARD_LOG` set, for that one start only.
`./install.sh` again with a newer package changes only the panel. Way back: `~/Library/Application Support/Tablet Controls/undo.sh`; it also brings back the settings of the day of the installation.
`test/scripts.sh` tries both scripts in made-up homes, `test/scripts.sh each` also lets every single order in them fail once (some minutes).
`tablet-controls --look` (in the app's `Contents/MacOS`) prints what the panel finds and changes nothing.

## Add-ons

A folder in `~/Library/Application Support/Tablet Controls/Add-ons` with two files. `agent.plist` is the launchd job of the add-on's own program. `tile.plist` says what the panel shows: `Title`, `Symbol` (an SF Symbol), `Line`,
`Domain` (the program's preferences) and `Settings`, each with `Key`, `Title`, `Usual`, and for a number `Least`, `Most`, `Step`. The panel starts and stops the job and writes those settings. It loads no code of an add-on.
There is one: `addons/touchpad`, off by default.

## Licence

BSD-2-Clause-Patent, see `LICENSE`. The keyboard's words and the PIN's rules come from the OPPO Pad Mini project's programs. No artwork of Apple's: symbols come from the system, the icon is drawn by `test/icon.swift`.
