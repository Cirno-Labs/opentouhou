# th09 changelog

## Unreleased

- Added the original's MIDI music, played through a SoundFont, the
  player's own SC-88 or SC-88Pro ROMs, or a system MIDI port.
- Fixed the stage music, which stayed silent after a continue.
- Fixed "%%" in English text, which showed both percent signs.
- Fixed the title music, which the original asks for as each match
  starts, just before the match's own music.
- Fixed the title music, which began for a moment as the score entry
  opened after a game.

## 1.2.0 (2026-12-28)

- Added reading the data from a zip beside the program.
- Added dropping the data on the program.
- Changed the choice of language by the system language to include a
  language pack that another pack needs, such as English under German.
- Changed the packages to ship othpatch 1.2.0.

## 1.1.0 (2026-12-27)

- Changed the patches to the ones that othpatch installs from
  https://patches.opentouhou.org/. The game no longer reads thcrap
  patches.
- Changed the packages to ship othpatch 1.1.0.

## 1.0.0 (2026-12-22)

- Added th09, compatible with original-format replays.
- Added native packages for Windows, Linux and macOS.
- Added network matches over UDP between two copies of oth09, in place
  of the original's DirectPlay.
- Added English and other languages through othpatch.
- Added smooth motion between ticks on fast displays.
- Added `[video] scaling` in config.ini: sharp, smooth or integer
  scaling of the screen to the window.
- Added F3 to switch between sharp, smooth and integer scaling.
- Added F4 to turn the smoothing between frames on or off.
- Added F11 and Alt+Enter to switch between window and fullscreen.
- Added rebindable keys, gamepad and joystick buttons for both players.
- Added portable mode with a `portable.txt` beside the game.
- Added `--user-dir` to keep your files in another folder.
- Added `--tick-rate` to run the game slowly, to see the smoothing.
- Added a message box when the game cannot start or stops on an error.
- Added a log of the last start in `oth09.log` in the user folder.
- Added support for paths longer than 260 characters on Windows.
