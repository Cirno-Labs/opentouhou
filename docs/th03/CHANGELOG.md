# th03 changelog

## Unreleased

- Added MIDI music from mods: with `music = midi`, a mod's
  `midi/<name>.mid` plays in place of the FM song of that name.
- Added English through othpatch and on the web page.
- Added a second row to the stage intro titles: a translation that
  sets `intro_title2_<character>` in `[stage]` gets the layout of
  xJeePx's English patch, with the portraits and stage number moved up.
- Changed a picture to take the images of every patch, from the
  lowest patch up, instead of only the highest patch's.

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

## 1.1.0 (2026-12-14)

- Fixed `--help` beside a mistyped option, which reported the mistake
  instead of printing the help.
- Fixed occasional crackling in the music and sound effects.

## 1.0.1 (2026-12-09)

- Fixed the icon's color balance.
- Fixed the start, which skipped the ZUNSOFT logo.

## 1.0.0 (2026-12-02)

- Added th03, a native port that plays the original game from its own
  files.
- Added native packages for Windows, Linux and macOS, and the web
  player, which plays the game in a browser.
- Added support for zip and PC-98 hard disk image (.hdi) files to
  `--data`: a zip of the game folder, or an .hdi of the game, bare or in
  a zip, read without unpacking.
- Added `[video] scaling` in config.ini: sharp, smooth or integer
  scaling of the screen to the window.
- Added F11 and Alt+Enter to switch between window and fullscreen.
- Added rebindable keys, gamepad and joystick buttons for each player.
- Added screenshots with F12 or Print Screen.
- Added portable mode with a `portable.txt` beside the game.
- Added `--user-dir` to keep your files in another folder.
- Added settings in config.ini, taken from YUME.CFG on the first start.
- Added score files in the user folder, taken from YUME.NEM on the first
  start.
- Added the built-in Shinonome 16 font for the text of the PC-98 font
  ROM, or a dump of the ROM in `opentouhou/fonts/`.
- Added a message box when the game cannot start or stops on an error.
- Added a log of the last start in `oth03.log` in the user folder.
- Added a default-on fix that keeps a held confirmation from advancing
  successive menus, dialogue and ending waits; disabling
  `[fixes] debouncing` restores the original.
