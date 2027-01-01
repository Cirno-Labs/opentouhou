# th04 changelog

## Unreleased

- Added MIDI music from mods: with `music = midi`, a mod's
  `midi/<name>.mid` plays in place of the FM song of that name.
- Added English through othpatch and on the web page.
- Added the point numbers to the pictures that a translation can
  replace, as `images/pointnum.bmp.png`.
- Changed a picture to take the images of every patch, from the
  lowest patch up, instead of only the highest patch's.
- Fixed a stop on Easy at low play performance, when an enemy fired
  a ring that the tuning had cut to no bullets.

## 1.3.1 (2026-12-28)

- Changed translations to take one image per data file,
  `images/<file>.png` at the file's full size, in place of the pieces
  that `images.toml` placed; translations in the old layout show the
  original's images until they are repacked.

## 1.3.0 (2026-12-28)

- Added reading the data from an .hdi or zip beside the program.
- Added dropping the data on the program.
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

## 1.0.0 (2026-12-09)

- Added the initial TH04 host with original data checks.
- Added native packages for Windows, Linux and macOS, and the web
  player, which plays the game in a browser.
- Added TH04 startup, title, options and character selection menus with
  their music transitions.
- Added TH04 score browsing and the music room.
- Added the six normal TH04 stages with dialogue, music titles, bombs and
  pause.
- Added the TH04 Extra stage, both sister fights and the clear bonus.
- Added TH04 Game Over, Continue and score-name entry.
- Added TH04 ending cutscenes, the staff roll, verdict and congratulations.
- Added import of original TH04 options on the first native run.
- Added TH04 high-score storage in the user folder.
- Added a default-on fix for bold text, which the original draws with
  a part of each letter repeated 15 pixels to its right, as in the song
  titles of the music room; disabling `[fixes] bold_text` restores the
  original.
