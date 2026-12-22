# th07 changelog

## Unreleased

- Added `--tick-rate` to run the game slowly, which shows the
  smoothing between frames on a 60 Hz or 30 Hz screen.
- Added the loading screen that the original shows for a frame when a
  game starts or restarts, and when it goes back to the title from
  another screen, such as the score screen, the music room or a game.
- Changed how the game frees its sound effects when it quits: all at
  once instead of one by one, so it quits a little sooner.
- Changed the replay menu's undefined slowdown value to read `-nan%`
  on every platform, where the original shows a garbled `-1.#IO%`.
- Fixed the replay menu's date of a replay whose date fills all six
  bytes, which dropped the last character the original shows.
- Fixed faint noise in the stage backgrounds, such as stage 4's
  turning swirl, and in other sprites, which were placed on the screen
  another way than in the original and so sampled their textures a
  hair differently.
- Fixed the English patch's katakana and other Japanese text in an
  English line, which was drawn a little smaller than in the original,
  so the rest of the line was a pixel off.
- Fixed a stage tint, such as a bomb's, that could stay on for one more
  frame after it ended.
- Fixed the key configuration, where a joystick button did not swap with
  a row that showed the same number.
- Fixed the English patch's boss nameplates from stage 4 onward, which
  could show another boss's name and title.
- Fixed the soft edges of the game's text, such as spell card names,
  which were blurrier than in the original.
- Fixed the strokes of the game's bold text, such as spell card names,
  whose horizontal lines were thinner and dimmer than in the original.
- Fixed the soft edges of the game's text, such as spell card names,
  whose blend with the shadow behind was a shade lighter than in the
  original.
- Fixed the soft edges of the game's text, such as spell card names,
  where a few pixels of each letter were a shade off the original's.
- Fixed the width of the English patch's text, such as spell card
  names, which was a few pixels wider than in the original.
- Fixed the fog of the stage backgrounds, which was too dark in places:
  it now fades between corners as in the original.
- Fixed the soft edges of some sprites, which differed slightly from
  the original's.
- Fixed Marisa B's bomb lasers, whose sprites and damage boxes sat a
  fraction of a pixel off the original's.
- Fixed the size, spacing and height of the "？？？？？" of unseen
  spell cards in the score screen's spell card list in English, which
  differed from the original's.
- Fixed the percent sign of the English patch's spell card names, such
  as "Resurrection Butterfly -10% Reflowering-", which showed twice.
- Fixed the number that the key configuration shows for the gamepad's
  start button, the menu's default: 04 as in the original, not 07.
- Fixed the default joystick buttons of the menu and skip, which were
  the other way round from the original's: menu is button 4, skip 3.
- Fixed the pulse of the border's sign at the bottom left of the
  playfield, which ran a frame ahead of the original's.
- Fixed the width of the English patch's lines that hold a symbol, such
  as an arrow, which were a few pixels wider than in the original.
- Fixed a few pixels of the game's text, such as spell card names, and
  of shrunk screen captures, whose color was a shade off from the
  original.
- Fixed the lowest row of letters that reach below the line, such as
  the tail of y in spell card names and music room comments, which
  was dimmer than in the original.
- Fixed the letter pairs of the English patch's endings, such as fi
  and ky, which the original joins into one narrower letter.
- Fixed the italic words of the English patch's text, which leaned
  less than in the original and left a wider space after them.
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
- Fixed the boss's health bar, the dialogue box as it opens and the
  power gauge, which grew in steps at high frame rates instead of
  smoothly.
- Fixed faint noise in the colors of the stage backgrounds, which
  took their color a hair differently from the original.
- Fixed the spell card bonus and counts on the spell card's bar,
  which moved in steps at high frame rates instead of smoothly.
- Fixed the circles of shapes that orbit some enemies, which turned a
  fraction of a pixel off the original.
- Fixed faint noise along the trails that some enemies leave behind,
  which were placed on the screen another way than in the original and
  so sampled their textures a hair differently.
- Fixed the size and place of sprites set in the 3D scene, which
  could be a pixel off the original's.
- Fixed the scroll of the enemies' trails, which stepped once a frame
  of the game while the rest moved smoothly at high refresh rates.
- Fixed the size of the stage's sprites that turn to face the camera,
  such as the extra stage's background, which could be a pixel wider or
  taller than in the original.

## 1.1.0 (2026-12-14)

- Changed patches that change play: replays now save with them too.
- Changed the `Patches folder` line of `--help` to `Mods folder`.
- Fixed `--help` beside a mistyped option, which reported the mistake
  instead of printing the help.
- Fixed a potential crash when a game ends.
- Fixed occasional crackling in the music and sound effects.

## 1.0.2 (2026-12-08)

- Fixed the Graphic option, which Left and Right now switch between
  32Bit and 16Bit; 16Bit draws in 16-bit color.
- Fixed a faint tint on the last frame of color fades.
- Fixed the pause and continue menus, which did not blur and dim the
  game behind them.
- Fixed a stage clear on the frame of the last death, which lost its
  bonus.
- Fixed the chosen row of the replay, stage and practice menus, which
  lacked the highlighted font.
- Fixed the replay speed beside the frame rate, which showed before the
  first measurement.
- Fixed the title menu after the Phantasm splash, which slid in a frame
  late.

## 1.0.1 (2026-11-29)

- Added the web player, which plays the game in a browser.
- Added folder selection to the web player.
- Added support for zip files to `--data`: a zip of the game folder,
  read without unpacking, with music streamed from the zip.
- Added the punctuation and international keys of Japanese keyboards to
  the keys that `config.ini` bindings can name.
- Changed web audio playback to reduce interruptions during slow frames.
- Fixed a brief background jump when the scrolling stage camera resets.

## 1.0.0 (2026-11-20)

- Added th07, compatible with original-format replays.
- Added the optional replay_desync fix, on by default: replays keep
  their saved stage scores, and replays recorded with VsyncPatch no
  longer skip a line of dialogue after a pause.
- Added the optional input_lag fix, off by default: the game acts on a
  button press a frame sooner, as with VsyncPatch.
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
- Added a log of the last start in `oth07.log` in the user folder.
- Added support for paths longer than 260 characters on Windows.
