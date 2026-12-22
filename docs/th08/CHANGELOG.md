# th08 changelog

## Unreleased

- Added `--tick-rate` to run the game slowly, which shows the
  smoothing between frames on a 60 Hz or 30 Hz screen.
- Changed the replay menu's undefined slowdown value to read `-nan%`
  on every platform, where the original shows a garbled `-1.#IO%`.
- Fixed the English patch's katakana and other Japanese text in an
  English line, which was drawn a little smaller than in the original,
  so the rest of the line was a pixel off.
- Fixed English text, which was drawn half a pixel higher than in the
  original.
- Fixed stale HUD values in sparse native replay screenshots.
- Fixed the 3D stage backgrounds and sprites, which were projected
  onto the screen with slightly different rounding from the original,
  so their edges could sit a pixel off.
- Fixed the smoothing between frames at high refresh rates, where the
  camera of a new screen or stage could slide in from the one before,
  or one part of the screen could slide toward another.
- Fixed 3D sprites and stage objects that turn, which shrank between
  frames in the smoothing at high refresh rates.
- Fixed fading sprites, which faded in steps of a frame of the game
  while they moved smoothly at high refresh rates.
- Fixed scrolling textures, such as those of the stage backgrounds,
  which scrolled in steps of a frame of the game while the rest moved
  smoothly at high refresh rates.
- Fixed the spell card and bomb banners, whose portraits, names and
  bars moved in steps at high frame rates instead of smoothly.
- Fixed the boss's health bar, the dialogue box as it opens and the
  power gauge, which grew in steps at high frame rates instead of
  smoothly.
- Fixed faint noise in the colors of the stage backgrounds, which
  took their color a hair differently from the original.
- Fixed the spell card bonus and counts on the spell card's bar,
  which moved in steps at high frame rates instead of smoothly.
- Fixed the replay menu's undefined slowdown value, which showed a
  shorter label than in the original.
- Fixed 3D sprites tilted about the x or y axis, whose matrix could be
  a bit off the original's, which could move an edge by a pixel.
- Fixed Marisa's bomb beam, whose sprites sat a fraction of a pixel
  off the original's.
- Fixed the circles of shapes that orbit some enemies, which turned a
  fraction of a pixel off the original.
- Fixed the spell card gauges in the spell practice menu, and the
  scroll of the enemies' trails and some effects, which stepped once a
  frame of the game while the rest moved smoothly at high refresh rates.
- Fixed the "Now Loading" text after an info screen of the title, which
  faded out a step late and on a different frame of its animation.
- Fixed the far bamboo of stage 4 and other line-shaped scenery
  fading into the fog, whose far ends were a shade darker than in the
  original.
- Fixed the size and place of sprites set in the 3D scene outside the
  stage camera, such as some bullets and spell card effects, which
  could be a pixel off the original's.
- Fixed ring effects, whose edges sat a fraction of a pixel off the
  original's.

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
