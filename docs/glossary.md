# Glossary

This document names the concepts that more than one game has. Code,
comments and documents use these names. Each entry gives the name in
bold and says what it is.

The word "record" names no concept here. It is easy to read as a high
score, so names avoid it.

## Text

- **Box**: in a translation, one window of text, which holds a few
  lines and stays until the player presses a key.
- **Byte**: one raw byte of encoded text, such as either half of a
  two-byte Shift-JIS code. Code that walks or counts the encoding says
  byte.
- **Code point**: one letter of an encoded string as a number: a
  Unicode scalar value, or a JIS or Shift-JIS code. Text holds code
  points; a glyph is what is drawn for one.
- **Glyph**: one drawn letter or symbol of text, such as a font image
  or a gaiji. The code point that selects it is its code.

## Play

- **Character**: a playable person, such as Reimu or Marisa, and nothing
  else. A letter of text is a code point, a byte or a glyph.
- **Difficulty**: the level that the player picks before a run: Easy,
  Normal, Hard, Lunatic, and Extra or Phantasm for the bonus stages.
- **Rank**: the hidden value that makes enemies fire more as a run goes
  well, within limits that the difficulty sets.
- **Run**: one game played, from the start or a continue to the game
  over or the ending.
- **Session**: the state of the run being played: the score, the lives,
  the bombs, the power, the rank and the choices that started the run.
- **Shot**: the pair of a character and a shot type, as the player picks
  it.
- **Shot type**: one of the weapon sets of a character.

## Scores

- **Chunk**: one section of a score file, with a header that gives its
  kind and size. The th02 and th03 files have one chunk per high score
  list.
- **Clear marker**: the value in a high score list chunk that tells
  whether the game was cleared on that difficulty.
- **Clears**: the stages that one shot has cleared on each difficulty,
  without and with continues, with 99 for the whole game. Some games
  keep only one flag per shot for the main game and one for Extra.
- **High score**: one entry of a high score list: the name, the score,
  the stage reached and what the game keeps beside them, such as the
  shot or the date.
- **High score list**: the best high scores of one difficulty, or of
  one difficulty and one shot, best first.
- **High scores**: all the high score lists of a game.
- **Last name**: the name that the player entered last, which the name
  entry shows first.
- **Name entry**: the screen after the game over or the ending where
  the player types a name into a high score list.
- **Play stats**: how long the game has run and has been played, and the
  play counts by difficulty and shot.
- **Practice score**: the best score of one shot on one stage and
  difficulty in stage practice.
- **Progress**: what a score file holds besides the high scores: the
  clears, the spell card history, the practice scores, the last name and
  the play stats.
- **Score file**: the file that holds the high scores and the progress
  of a game, such as `score.dat`.
- **Spell card history**: for one spell card, how often it was met and
  captured and the best bonus, in total or by shot.

## Scenes and menus

- **Edge**: one row of a game's scene table: the event that it takes
  from a scene and the move that follows, a switch, a push or a pop.
- **Event**: what a scene tells the scene driver has happened, such as
  a pause or a stage clear.
- **Gate**: the state of one menu page: whether it is drawn, and whether
  it takes input, which it does only after all keys are released.
- **Idle frame**: the frames since the last key in a menu. When enough
  pass, the title starts a demo.
- **Menu**: the list of rows on the title that the player moves the
  selection over and picks from. One page of it shows at a time.
- **Menu page**: one list of rows of the menu, such as the main page or
  the options.
- **Opening**: the scene that starts the title program anew, such as
  after a demo or a match, and then hands over to the title.
- **Scene**: one part of a program that the scene driver runs, such as
  the title, gameplay, the pause menu or the ending.
- **Selection**: the row of a menu page that the cursor is on.
- **Shutdown**: the event that ends the program, the same in every game:
  a scene sends `SCENE_EVENT_SHUTDOWN` when the player quits the program.
- **View**: a read-only global through which a module shows state that
  it owns, `extern const T *const g_Name;`.

## PC-98 data

- **Palette file**: a file of 16 four-bit RGB triplets that a PC-98
  game loads as its analog palette.
- **Pattern**: one sprite image of a PC-98 game, held as five top-down
  planes, alpha first, or as tiny packets. A pattern bank holds the
  patterns of one BFNT file.
- **Tiny packets**: the form of a pattern with at most four colors: per
  color, a header with the color and a one-bit plane of its pixels,
  ended by two zero bytes.

## Config

- **Engine config**: the config that the engine follows, a JSON object
  that patches and a mod's `opentouhou/engine_config.json` merge into
  key by key. Sections ending in `_layout` change only what is drawn.

## Translations

- **Data file**: a file of the original game whose text a translation
  can edit, named by the path that its loader opens.
  [TRANSLATIONS.md](TRANSLATIONS.md) describes translations.
- **Edit**: one statement of a translation's section, which changes one
  unit of the data file, or the file's image.
- **Entry**: in a translation, one item of a fixed list in a data file,
  such as the comment of one music room track.
- **Key**: the name of a unit in a translation: numbers joined by dots,
  such as `0.2`.
- **Script**: a data file that the game plays as a list of commands,
  such as a cutscene, an ending or a dialogue.
- **Section**: the part of a translation that edits one data file.
- **Span**: a stretch of a script's text that the game shows without a
  break, up to a line break, a new box or a wait for a key.
- **Translation**: the TOML files among the game's files, such as
  `strings.toml`, that put the game's text into another language.
- **Unit**: the smallest piece of a data file that a translation can
  change: a span, a line of a box or a line of an entry.
