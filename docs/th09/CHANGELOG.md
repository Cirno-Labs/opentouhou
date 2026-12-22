# th09 changelog

## Unreleased

- Added the initial th09 host.
- Added `--tick-rate` to run the game slowly, which shows the
  smoothing between frames on a 60 Hz or 30 Hz screen.
- Fixed the 3D stage backgrounds and sprites, which were projected
  onto the screen with slightly different rounding from the original,
  so their edges could sit a pixel off.
- Fixed the sprites drawn flat on the screen, such as the HUD and the
  text, which could sit half a pixel off from the original.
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
- Fixed the enemy markers below the play areas and the dialogue
  portraits, which moved in steps at high frame rates instead of
  smoothly.
- Fixed the extra attacks flying from one play area to the other,
  which moved in steps at high frame rates instead of smoothly.
- Fixed the match result drawn across both play areas, which moved in
  steps at high frame rates instead of smoothly.
- Fixed 3D sprites tilted about the x or y axis, such as the stage's
  stairs, whose matrix could be a bit off the original's, which moved
  some edges by a pixel.
- Fixed the stage camera's sway, which on some frames sat a little off
  the original's, so the whole 3D background shifted by a shade.
- Fixed the discs and bursts of the charged attacks, the focus and
  impact effects, and the scroll of the enemies' trails, which stepped
  once a frame of the game while the rest moved smoothly at high
  refresh rates.
