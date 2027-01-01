# th05 changelog

## Unreleased

- Added MIDI music from mods: with `music = midi`, a mod's
  `midi/<name>.mid` plays in place of the FM song of that name.
- Added English through othpatch and on the web page.
- Added the point numbers to the pictures that a translation can
  replace, as `images/pointnum.bmp.png`.
- Changed the attract demos to play the original dialogue under a
  translation, so that their recorded inputs stay in step.
- Changed a picture to take the images of every patch, from the
  lowest patch up, instead of only the highest patch's.
- Fixed a stop while loading with English, whose pictures needed more
  room than the assets had.

## 1.2.1 (2026-12-28)

- Changed translations to take one image per data file,
  `images/<file>.png` at the file's full size, in place of the pieces
  that `images.toml` placed; translations in the old layout show the
  original's images until they are repacked.

## 1.2.0 (2026-12-28)

- Added reading the data from an .hdi or zip beside the program.
- Added dropping the data on the program.
- Changed the packages to ship othpatch 1.2.0.
- Fixed music and sound effects dropping out on some sound setups.

## 1.1.0 (2026-12-27)

- Added `--tick-rate` to run the game slowly, which shows the
  smoothing between frames on a 60 Hz or 30 Hz screen.
- Added translations: a mod may carry a `translation.txt` that puts the
  game's menus, dialogue, endings and music room into another language.
- Added a font for the letters that the PC-98 font lacks, such as ł, ő
  or ș, so that translations may use them.
- Changed the packages to ship othpatch 1.1.0.

## 1.0.0 (2026-12-14)

- Added the initial TH05 host with original data checks.
- Added native packages for Windows, Linux and macOS, and the web
  player, which plays the game in a browser.
- Added TH05 startup, title, options and character selection menus for
  Reimu, Marisa, Mima and Yuuka, with their music transitions.
- Added TH05 score browsing and the music room with its piano.
- Added the six normal TH05 stages with their midbosses, the bosses
  from Sara to Shinki, dialogue, bombs and pause.
- Added the TH05 Extra Stage with Alice and its unlock per character.
- Added TH05 Game Over, Continue and score-name entry.
- Added the good, bad and Extra endings of every character, the staff
  roll, the all-cast roll and the verdict.
- Added the attract demos, including the hidden Extra demo once all four
  characters cleared the Extra Stage.
- Added import of original TH05 options from `MIKO.CFG` on the first
  native run, and of high scores from `GENSOU.SCR`.
- Added TH05 high-score storage in the user folder.
- Added a default-on fix for bold text, which the original draws with
  a part of each letter repeated 15 pixels to its right; disabling
  `[fixes] bold_text` restores the original.
