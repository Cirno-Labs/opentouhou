# th10 changelog

## Unreleased

- Fixed "%%" in English text, which showed both percent signs.
- Fixed the stop of the music at a stage start, which came as the stage
  began loading, not as its music starts, as in the original.
- Fixed the game over music, which started a frame late.
- Fixed quitting from the title, which did not stop the music first, as
  the original does.
- Fixed the enemy timers in the slowdown after Kanako's defeat, which
  ran at the speed from before the slowdown changed, not at the new one
  as in the original.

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

## 1.0.0 (2026-12-26)

- Added th10, compatible with original-format replays.
- Added native packages for Windows, Linux and macOS.
- Added English and other languages through othpatch.
- Added smooth motion between ticks on fast displays.
- Added `[video] scaling` in config.ini: sharp, smooth or integer
  scaling of the screen to the window.
- Added F3 to switch between sharp, smooth and integer scaling.
- Added F4 to turn the smoothing between frames on or off.
- Added F11 and Alt+Enter to switch between window and fullscreen.
- Added screenshots in PNG or JPEG with F12 or Print Screen.
- Added rebindable keys, gamepad and joystick buttons.
- Added portable mode with a `portable.txt` beside the game.
- Added `--user-dir` to keep your files in another folder.
- Added `--tick-rate` to run the game slowly, to see the smoothing.
- Added reading the game data from a zip of the game folder.
- Added your own font files in place of the fonts that the game uses.
- Added a message box when the game cannot start or stops on an error.
- Added a log of the last start in `oth10.log` in the user folder.
- Added support for paths longer than 260 characters on Windows.
