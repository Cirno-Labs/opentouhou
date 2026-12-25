# Translations

A translation puts a game's text into another language without
touching the original data files. It is a file named `translation.txt`
that a mod ships among the game's files. At startup the game reads it
and edits the text of the assets that it has loaded from the original
files. This document describes that file and the words used for its
parts. [ARCHITECTURE.md](ARCHITECTURE.md#translations) describes where
the code reads and applies it.

## Words

These words name the parts of a translation and of the data files that
it edits. [Glossary](glossary.md) lists them too.

- **Data file**: a file of the original game that holds text, such as
  a dialogue script or the music room comments. A data file is named by
  the path that the game's loader opens, such as `op/_music.txt`.
- **Section**: the part of `translation.txt` that edits one data file.
  It starts with the data file's path in square brackets and lasts
  until the next section starts.
- **Unit**: the smallest piece of a data file that a translation can
  change: a span of a script, a line of a dialogue box, or a line of an
  entry. Script, span, box and entry are described below.
- **Key**: the name of one unit, such as `4` or `0.2`: one or more
  numbers joined by dots, each counted from 0. What the numbers count
  depends on the data file. Each game's
  `src/thNN/assets/translator/apply.h` lists its data files and the
  shape of their keys.
- **Edit**: one statement of a section. It replaces the text of a unit,
  deletes the unit, inserts commands before or after it, or pastes an
  image onto the data file's picture.

Most data files hold their text in one of two ways: as a script, or as
a list of entries.

- **Script**: a data file that the game plays as a list of commands.
  Some commands draw glyphs; others break the line, wait for a key,
  change the color or show a face. Cutscenes, endings and most
  dialogue are scripts.
- **Span**: a stretch of a script's text that the game shows without a
  break: the glyphs up to the next command that ends text, such as a
  line break, a new box or a wait for a key. A script that shows
  "Hello", breaks the line, shows "there", opens a new box and shows
  "Bye" has three spans: "Hello", "there" and "Bye". When a span's text
  is replaced or deleted, the commands among its glyphs, such as a
  color change, stay, after the new text. A replacement with a block
  (see below) places its own colors, delays and keys: those among the
  glyphs go, and the others stay after the new text.
- **Box**: one window of text, which holds a few lines and stays until
  the player presses a key. In th02 and th04 a dialogue key names a box
  and a line in it: `2.1` is the second line of the third box. th05's
  dialogue key puts the character first: `1.2.1`. In the other scripts,
  a span's key is its number in the script. th02's dialogue is not a
  script: it is a list of boxes, each of two lines. Extra lines are
  dropped with a warning, and a missing line stays blank.
- **Entry**: one item of a fixed list in a data file, such as the
  comment of one music room track or one commentary of the verdict
  screen. Its key is its number. When an entry has several lines, the
  key adds the line: `0.1` is the second line of the first entry. The
  game picks entries by their number, so a translation cannot add or
  remove entries: when the edits of a section would, the original
  entries stay, with a warning.

The keys of each game, in short:

| Game | Dialogue | Endings | Music room | Other |
|---|---|---|---|---|
| th02 | `<box>.<line>` | entry | `<track>.<line>` | |
| th03 | span | span | `<track>.<line>` | winner messages: `<message>.<line>` |
| th04 | `<box>.<line>` | span | `<track>.<line>` | verdict: entry |
| th05 | `<character>.<box>.<line>` | span | `<track>.<line>` | verdict, stage titles: entry |

## Format

The file is UTF-8, with or without a byte order mark, with one
statement per line. Words are separated by spaces or tabs. A `#` at the
start of a line, or after a space or tab, starts a comment that runs to
the end of the line.

Three statements may stand anywhere, inside a section or outside:

- `game th04` and `language en` say which game and language the file
  is for. They are for people; the game does not check them.
- `include dialogue.txt` reads another file at that point, with its
  path relative to the file that names it. The included file starts in
  the section that is open; after it, the including file goes on in its
  own section.

A line in square brackets starts a section. `[strings]` starts the
strings section (see below); any other name is the path of a data
file. Case does not matter in that path, and `\` counts as `/`. A
section may appear more than once; its edits add up.

These are the edits of a data file's section:

- `line KEY TEXT` replaces the text of the unit with TEXT. A block may
  follow it in indented lines, as after `before`: its commands come
  after TEXT, as part of the unit. In a script, that is how a color
  change goes into the middle of a span; in a list of lines, each
  `text` of the block adds one more line.
- `delete KEY` removes the unit.
- `before KEY` and `after KEY` insert a block of commands before or
  after the unit. The block is the indented lines that follow.
- `image PATH [X Y]` pastes the image at PATH onto the picture that
  the game loads from the data file, with its top left pixel at column
  X and row Y (0 0 when left out). PATH is a PNG file among the game's
  files, usually one of the mod's own, relative to the file that names
  it; it holds no spaces. The section is named after the data file as
  the game opens it, folder included, such as `op/slb1.pi` or
  `ZUN.COM`. A file of several images (a CDG, CD2 or BFT file, or the
  gaiji) is one sheet: its images side by side, left to right in file
  order, as tall as one image. Every opaque pixel of the image takes
  the nearest color of the palette that the game draws the picture
  with. Transparent pixels depend on the format: a PI picture has no
  transparency, so there they keep the picture; on a picture that has
  transparency (CDG, CD2, BFT, gaiji) they make the pixel transparent,
  which erases text wider than its translation. In th01, the comment
  of `Translator_Apply` in `assets/translator/apply.h` lists the
  pictures that take images; in th02 to th05 every picture with text
  takes them.

Everything after the key is the text, with the spaces and tabs at its
ends dropped. In text, write `\n` for a line break, `\t` for a tab,
`\r` for a carriage return, `\s` for a space, `\#` for `#` and `\\` for
a backslash.

A block holds one command per line:

- `text TEXT` adds TEXT. In a script, write `\n` in it to break the
  line.
- `box` waits for a key and starts a new box.
- `color N` draws the text after it in color N.
- `gaiji N` draws gaiji character N.
- `delay N` waits N frames.
- `key` waits for a key. `key N` waits for a key, but at most N
  frames; `key 0` waits as long as it takes.

These are all the commands a block may hold; any other name is skipped
with a warning. Pictures, faces, music and fades stay as the original
has them. Each kind of script takes only the commands it has, and
writes `key` in one of the two ways; any other is skipped with a
warning:

| Game | Cutscenes and endings | Dialogue |
|---|---|---|
| th03 | `color N`, `delay N`, `key` | as cutscenes |
| th04 | `color N`, `gaiji N`, `delay N`, `key N` | `gaiji N`, `key N` |
| th05 | `color N`, `gaiji N`, `delay N`, `key N` | `gaiji N`, `key` |

## Strings

The `[strings]` section holds the game's own text, such as the labels
of its menus, one line per string: its key, `=`, then its text. The
keys are the `STRING` ids in `src/thNN/strings.h`, which also holds
each default text; a translation overrides the keys it gives:

```
MUSIC_ROOM_TRACK_12 = Until the Moment I Fall
MUSIC_ROOM_TRACK_10 = \s\s\sAngel Legend
```

The spaces and tabs around `=` are dropped, so a space at the start of
the text is written `\s`. Lining up the `=` of a section is optional.
The text follows the rules of an edit's text (see above), and may hold
`=` itself: only the first one separates.

A line with a key that the game lacks, a key that its copy gave
before, or a text that takes other printf arguments than the default
text (`%d`, `%s` and the like), is skipped with a warning.

Loaders copy strings into their assets while they load, so this
section cannot wait until loading is done like the others. The game
takes its strings before any loader runs. Every other section is
applied once all assets are loaded.

## Several translations

Each mod may carry a `translation.txt`; the game itself carries none.
The game reads every copy, from the lowest priority up. When two
copies replace or delete the same unit, or set the same string, the
later copy wins. The blocks that two copies insert at the same unit
are all added, in the order they were read.

## thcrap patches

A thcrap patch can still replace whole files of th01 to th05, such as
images. Its text patches (`stringdefs.js` and the `.jdiff` files) are
not read for these games: their text is translated only through
`translation.txt`.

## Mistakes

A mistake never stops the game. Each of these is skipped with a warning
that names the file and line where it was written:

- a line that is not a statement, or a statement with missing words;
- an include of a file that does not exist, or of a file that is being
  read already, which would loop;
- a section for a data file that the game never opens, which usually
  means a mistyped path;
- an edit whose key the data file does not have;
- a block command that the format lacks or the script does not take,
  or with the wrong numbers;
- a `[strings]` line with a key that the game lacks or that its copy
  gave before, or with other printf arguments than the default text.

A character that the game's font lacks is not skipped: it shows as a
blank space as wide as a kanji, with a warning.

## Example

This file translates a little of th04. The music room key is
`<track>.<line>`, the dialogue key `<box>.<line>` and the ending key
the number of a span.

```
# English text for th04, a small sample.
game th04
language en

[strings]
MAIN_MENU_HELP_START = Start the game

[op/_music.txt]
line 0.1    A cheerful tune for the title screen.
delete 0.5

[main/_DM00.TXT]
line 0.0    So this is the dream world?
after 0.1             # a new box after the second line
  box
  text  It looks just like home.
before 3.0
  gaiji 2             # a game command: draw gaiji 2

[op/_ED000.TXT]
line 4    And so the dream came to an end.
line 5    It was all a
  color 2
  text  \sdream
  color 1
  text  .
```

The strings section replaces the help line of the main menu's start
row. The music room section replaces the second line of the first
track's comment and removes its sixth line. The dialogue section
replaces the first line of the first box, adds a new box after the
second line of that box, and draws gaiji 2 before the first line of
the fourth box. The ending section replaces the fifth span, and the
sixth with text whose last word is drawn in color 2.
