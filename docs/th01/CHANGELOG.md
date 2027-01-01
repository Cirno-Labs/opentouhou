# th01 changelog

## Unreleased

- Added MIDI music from mods: with `music = midi`, a mod's
  `midi/<name>.mid` plays in place of the FM song of that name.
- Added English through othpatch and on the web page.
- Added translating the bonus total screen after each boss
  (`images/CLEAR3.GRP.png`).
- Added translating the HUD's labels (`images/MASK.GRF.png`).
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
- Added translations of the menus and other strings: a mod may carry a
  `translation.txt` that replaces them.
- Added a font for the letters that the PC-98 font lacks, such as ł, ő
  or ș, so that translations may use them.
- Changed the packages to ship othpatch 1.1.0.
- Fixed quitting from the title menu, which closed the game at once
  instead of stopping the music and fading to black as the original
  does.

## 1.1.0 (2026-12-14)

- Fixed `--help` beside a mistyped option, which reported the mistake
  instead of printing the help.
- Fixed occasional crackling in the music and sound effects.

## 1.0.1 (2026-11-29)

- Added the web player, which plays the game in a browser.
- Added folder selection to the web player.
- Added support for more editions of the game, such as fan translations.
- Added support for zip and PC-98 hard disk image (.hdi) files to
  `--data`: a zip of the game folder, or an .hdi of the game, bare or
  in a zip, read without unpacking.
- Added the punctuation and international keys of Japanese keyboards to
  the keys that `config.ini` bindings can name.
- Changed web audio playback to reduce interruptions during slow frames.
- Changed the music_restart fix into the debouncing fix, which also
  stops the press that confirms a high-score name from choosing Yes at
  the Continue prompt.
- Fixed the start failing with "Truncated GRF streams" on a MASK.GRF
  whose header gives the wrong plane sizes, as fan translations write
  it.
- Fixed the Orb hitting Kikuri up to 16 pixels too far to her right;
  it now hits her only where it does in the original.

## 1.0.0 (2026-11-22)

- Added th01, a native port that plays the original game from its own
  files.
- Added the optional music_restart fix, on by default: the music room
  starts a track once per confirm press instead of restarting it while
  the key is held.
- Added native packages for Windows, Linux and macOS.
- Added `[video] scaling` in config.ini: sharp, smooth or integer
  scaling of the screen to the window.
- Added F11 and Alt+Enter to switch between window and fullscreen.
- Added rebindable keys and gamepad buttons.
- Added screenshots with F12 or Print Screen.
- Added portable mode with a `portable.txt` beside the game.
- Added `--user-dir` to keep your files in another folder.
- Added settings in config.ini, taken from REIIDEN.CFG on the first
  start.
- Added score files in the user folder, read from the game folder
  until the first new score.
- Added the built-in Shinonome 16 font for the text of the PC-98
  font ROM, or a dump of the ROM in `opentouhou/fonts/`.
- Added a message box when the game cannot start or stops on an error.
- Added a log of the last start in `oth01.log` in the user folder.
