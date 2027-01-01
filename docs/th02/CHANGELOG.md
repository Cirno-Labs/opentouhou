# th02 changelog

## Unreleased

- Added the original's MIDI music, played through a SoundFont, the
  player's own SC-88 or SC-88Pro ROMs, or a system MIDI port.
- Added MIDI songs from mods, which replace the MMD song of the same
  name.
- Added English through othpatch and on the web page.
- Changed a picture to take the images of every patch, from the
  lowest patch up, instead of only the highest patch's.
- Fixed a translated stage music title to sit centred, as the
  original's do, and to be cleared whole whatever its width.

## 1.3.1 (2026-12-28)

- Changed translations to take one image per data file,
  `images/<file>.png` at the file's full size, in place of the pieces
  that `images.toml` placed; translations in the old layout show the
  original's images until they are repacked.

## 1.3.0 (2026-12-28)

- Added reading the data from an .hdi or zip beside the program.
- Added dropping the data on the program.
- Added a default-on fix for bold text, which the original draws with
  the leftmost stroke of a letter thinner than the rest; disabling
  `[fixes] bold_text` restores the original.
- Changed the packages to ship othpatch 1.2.0.
- Fixed music and sound effects dropping out on some sound setups.

## 1.2.0 (2026-12-27)

- Added `--tick-rate` to run the game slowly, which shows the
  smoothing between frames on a 60 Hz or 30 Hz screen.
- Added translations: a mod may carry a `translation.txt` that puts the
  game's menus, dialogue, endings and music room into another language.
- Added a font for the letters that the PC-98 font lacks, such as ł, ő
  or ș, so that translations may use them.
- Changed the packages to ship othpatch 1.1.0.
- Fixed the translated pause heading, which sat off centre and left
  part of a heading longer than the original's on screen.
- Fixed translated title menu labels, which sat off centre when they
  held letters other than ASCII.

## 1.1.0 (2026-12-14)

- Fixed `--help` beside a mistyped option, which reported the mistake
  instead of printing the help.
- Fixed occasional crackling in the music and sound effects.

## 1.0.1 (2026-12-09)

- Fixed the dialogue box before the Extra boss, which slid in solid
  instead of striped.

## 1.0.0 (2026-11-30)

- Added th02, a native port that plays the original game from its own
  files.
- Added native packages for Windows, Linux and macOS.
- Added support for zip and PC-98 hard disk image (.hdi) files to
  `--data`: a zip of the game folder, or an .hdi of the game, bare or
  in a zip, read without unpacking.
- Added `[video] scaling` in config.ini: sharp, smooth or integer
  scaling of the screen to the window.
- Added F11 and Alt+Enter to switch between window and fullscreen.
- Added rebindable keys and gamepad buttons, including the punctuation
  and international keys of Japanese keyboards.
- Added screenshots with F12 or Print Screen.
- Added portable mode with a `portable.txt` beside the game.
- Added `--user-dir` to keep your files in another folder.
- Added settings in config.ini, taken from HUUMA.CFG on the first
  start.
- Added score files in the user folder, read from the game folder
  until the first new score.
- Added the built-in Shinonome 16 font for the text of the PC-98
  font ROM, or a dump of the ROM in `opentouhou/fonts/`.
- Added a message box when the game cannot start or stops on an error.
- Added a log of the last start in `oth02.log` in the user folder.
- Added a default-on fix that omits the missing final bomb transition
  mask; disabling `[fixes] bomb_transition_overread` draws the memory that
  the original reads in its place.
