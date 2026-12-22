# th06 changelog

## Unreleased

- Added `--tick-rate` to run the game slowly, which shows the
  smoothing between frames on a 60 Hz or 30 Hz screen.
- Changed how the game frees its sound effects when it quits: all at
  once instead of one by one, so it quits a little sooner.
- Changed the replay menu's undefined slowdown value to read `-nan%`
  on every platform, where the original shows a garbled `-1.#IO%`.
- Fixed faint noise in the spell card backgrounds and other rotated
  sprites, which were placed on the screen another way than in the
  original and so sampled their textures a hair differently.
- Fixed the values at the right of the screen, such as the score and
  the power bar, which were a shade off the original's: like the
  original, the game now draws them over what the screen showed
  before, and most of them only when they change.
- Fixed the English patch's katakana and other Japanese text in an
  English line, which was drawn a little smaller than in the original,
  so the rest of the line was a pixel off.
- Fixed a one-frame blank screen when leaving the music room.
- Fixed the key configuration, where a joystick button did not swap with
  a row that showed the same number.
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
- Fixed the soft edges of some sprites, which differed slightly from
  the original's.
- Fixed the number of the menu button of a gamepad in the key
  configuration, which showed 07 instead of the original's 04.
- Fixed the edges of the play area while a bomb shakes the screen,
  which the bomb's shade darkened, unlike the original.
- Fixed the columns of yellow lights in stage 3's background, which
  the original hides behind the ground.
- Fixed the width of the English patch's lines that hold a symbol, such
  as an arrow, which were a few pixels wider than in the original.
- Fixed the loading of a damaged sprite file, which took gigabytes of
  memory before it failed: it now fails at once.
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
- Fixed the boss's "Enemy" label and health bar above the play area,
  which moved in steps at high frame rates instead of smoothly.
- Fixed the dialogue box as it opens and the power gauge, which grew
  in steps at high frame rates instead of smoothly.
- Fixed faint noise in the colors of sprites, which took their color
  a hair differently from the original.
- Fixed item score numbers drawn over the top edge of the play area
  while the screen shakes, where the original hides them behind what
  was drawn there the frame before.
- Fixed the size and place of sprites set in the 3D scene, which
  could be a pixel off the original's.
- Fixed the place of some effects that circle around a point in 3D,
  which could be a pixel off the original's.

## 1.1.0 (2026-12-14)

- Changed patches that change play: replays now save with them too.
- Changed the `Patches folder` line of `--help` to `Mods folder`.
- Fixed `--help` beside a mistyped option, which reported the mistake
  instead of printing the help.
- Fixed occasional crackling in the music and sound effects.

## 1.0.4 (2026-12-08)

- Fixed a faint tint on the last frame of color fades.
- Fixed a stage clear on the frame of the last death, which lost its
  bonus.
- Fixed distant effects, such as the squares around Rumia, which lacked
  the stage's fog.
- Fixed the pause and continue menus, which did not blur the game
  behind them.
- Fixed the default joystick buttons: pause is button 4 and skip
  button 3.
- Fixed the Graphic option, which Left and Right now switch between
  32Bits and 16Bits; 16Bits draws in 16-bit color.
- Fixed the key configuration's Default row: it sets shot and focus on
  button 0, bomb on button 1 and unbinds the rest.

## 1.0.3 (2026-11-29)

- Added the web player, which plays the game in a browser.
- Added folder selection to the web player.
- Added support for zip files to `--data`: a zip of the game folder,
  read without unpacking, with music streamed from the zip.
- Added the punctuation and international keys of Japanese keyboards to
  the keys that `config.ini` bindings can name.
- Changed web audio playback to reduce interruptions during slow frames.

## 1.0.2 (2026-11-20)

- Added loading of font files that you put in `opentouhou/fonts/` of
  the game folder, in place of fonts of the same name.
- Changed the program icon to a redrawn Remilia with an outline that
  stays visible on dark backgrounds.
- Changed package documents to `oth06_readme.txt` and
  `oth06_licenses.txt` so they do not replace the original game's readme.
- Changed the conversion of music and sound effects to the output rate,
  which keeps their high frequencies.
- Changed the text font to MS Gothic, as in the original, when the
  system has it, and to the bundled IPAGothic otherwise, instead
  of BIZ UDGothic.
- Changed the text of `--help` and of command-line errors to a new
  format.
- Changed the packages to ship othpatch 1.0.1.
- Fixed the missing frame rate display at the bottom of the screen, as
  in the original, outside ending scenes; `[game] show_fps` hides it.
- Fixed a gamepad or joystick button bound to both shoot and focus: it
  now focuses only after it is held for 8 frames, as in the original.
- Fixed some textures looking darker than in the original.
- Fixed transparency in translated textures.
- Fixed JPEG background colors and shading.
- Fixed a black screen showing instead of the startup logo.
- Fixed the timing of the startup logo's fade into the title screen.
- Fixed how stage backgrounds fade into fog with distance.
- Fixed faint, almost transparent sprite edges that the original does
  not draw.
- Fixed texture distortion and color seams across sprites and
  backgrounds, which split along the wrong diagonal.
- Fixed overlapping sprites drawing in the wrong order, and items, the
  player, bombs and spell card backgrounds showing outside the
  playfield.
- Fixed background fades starting from black instead of from the
  previous frame.
- Fixed sprites, the power bar, the dialogue box and translator notes
  sitting half a pixel off.
- Fixed enemies flashing white when player shots hit them, and sprites
  sampled without the original's smoothing.
- Fixed orbiting boss effects in dark, saturated colors instead of the
  original's pale tints.
- Fixed the spacing of bold translated text.
- Fixed the shading of text in spell names, dialogue and stage titles.
- Fixed the placement of translated stage and song titles.
- Fixed the shape of translator notes, and their weight in fonts that
  patches bring.
- Fixed the alignment of translated stage labels, bonus notices and
  spell card bonus labels.
- Fixed the colors of highlighted entries in the title, options and
  pad button menus.
- Fixed the options menu showing no color depth as chosen: it now shows
  32-bit color.
- Fixed the right half of translated Music Room comments.
- Fixed score widths and the untranslated clear label on translated
  results screens.
- Fixed the brightness of entries in the shot type select and the
  results menu.
- Fixed the selected rows of the replay menu, which showed in pink
  instead of the original's white selection font.
- Fixed dark lines along the edges of sprites, such as through the
  player select portraits, with smooth scaling and interpolation.

## 1.0.1 (2026-11-15)

- Fixed the message about missing game data on macOS when macOS starts
  a temporary copy of the program: it now tells how to stop that.

## 1.0.0 (2026-11-13)

- Added th06, compatible with the original down to its replays: the 17
  world record replays play back frame for frame.
- Added native packages for Windows, Linux and macOS.
- Added English and other languages through othpatch.
- Added smooth motion between ticks on fast displays.
- Added `[video] scaling` in config.ini: sharp, smooth or integer
  scaling of the screen to the window.
- Added F11 and Alt+Enter to switch between window and fullscreen.
- Added rebindable keys and gamepad buttons.
- Added portable mode with a `portable.txt` beside the game.
- Added `--user-dir` to keep your files in another folder.
- Added a message box when the game cannot start or stops on an error.
- Added a log of the last start in `oth06.log` in the user folder.
- Added support for paths longer than 260 characters on Windows.
