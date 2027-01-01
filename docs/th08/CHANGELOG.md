# th08 changelog

## Unreleased

- Added the original's MIDI music, played through a SoundFont, the
  player's own SC-88 or SC-88Pro ROMs, or a system MIDI port.
- Fixed "%%" in English text, which showed both percent signs.
- Fixed the beeps of the spell card timer, which played a frame earlier
  than in the original.
- Fixed a retry or a new game started during a bomb, which left the
  shots at a fifth of their damage until the next bomb ended.
- Fixed a retry or a new game started as the player was hit, which
  could stop the stage: no background, enemies or bullets.

## 1.3.0 (2026-12-28)

- Added reading the data from a zip beside the program.
- Added dropping the data on the program.
- Changed the choice of language by the system language to include a
  language pack that another pack needs, such as English under German.
- Changed the packages to ship othpatch 1.2.0.
- Fixed bold text in the Thai and Traditional Chinese translations,
  which was wider than the original's.

## 1.2.0 (2026-12-27)

- Changed the patches to the ones that othpatch installs from
  https://patches.opentouhou.org/. The game no longer reads thcrap
  patches.
- Changed the packages to ship othpatch 1.1.0.
- Fixed Japanese letters whose shapes differed slightly from the
  original's.

## 1.1.0 (2026-12-22)

- Added F3 to switch between sharp, smooth and integer scaling.
- Added F4 to turn the smoothing between frames on or off.
- Added `--tick-rate` to run the game slowly, to see the smoothing.
- Changed the replay menu's undefined slowdown to read `-nan%`, where
  the original shows a garbled `-1.#IO%`.
- Improved the smoothing at high refresh rates of:
  - fading sprites;
  - scrolling textures, such as the stage backgrounds;
  - the enemies' trails and some effects;
  - the spell card and bomb banners;
  - the boss's health bar;
  - the dialogue box as it opens;
  - the power gauge;
  - the spell card bonus and counts;
  - the spell practice menu's gauges;
  - 3D sprites that turn, which also shrank between frames.
- Fixed thin lines at the edges of sprites in a window larger than
  640x480:
  - colored lines with smooth scaling, such as under the logo;
  - lines between the tiles of the stage backgrounds.
- Fixed the smoothing at high refresh rates sliding the camera in from
  the previous screen.
- Fixed the English patch:
  - English text half a pixel too high;
  - small Japanese text in English lines.
- Fixed drawing that differed slightly from the original's:
  - 3D backgrounds and sprites a pixel off;
  - tilted 3D sprites a pixel off;
  - stage 4's far bamboo too dark in the fog;
  - Marisa's bomb beam a fraction of a pixel off;
  - ring effects a fraction of a pixel off;
  - shapes orbiting enemies a fraction of a pixel off;
  - faint noise in stage background colors;
  - "Now Loading" after a title info screen fading out late.
- Fixed stale HUD values in sparse native replay screenshots.

## 1.0.0 (2026-12-18)

- Added th08, compatible with original-format replays.
- Added native packages for Windows, Linux and macOS.
- Added English and other languages through othpatch.
- Added smooth motion between ticks on fast displays.
- Added `[video] scaling` in config.ini: sharp, smooth or integer
  scaling of the screen to the window.
- Added F11 and Alt+Enter to switch between window and fullscreen.
- Added rebindable keys.
- Added portable mode with a `portable.txt` beside the game.
- Added `--user-dir` to keep your files in another folder.
- Added a message box when the game cannot start or stops on an error.
- Added a log of the last start in `oth08.log` in the user folder.
- Added support for paths longer than 260 characters on Windows.
