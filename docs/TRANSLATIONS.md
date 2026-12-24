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
  change, such as one line of text. What a unit is depends on the data
  file.
- **Key**: the name of one unit, such as `4` or `0.2`: one or more
  numbers joined by dots, each counted from 0. What the numbers count
  depends on the data file.
- **Edit**: one statement of a section. It replaces the text of a unit,
  deletes the unit, inserts commands before or after it, or pastes an
  image onto the data file's picture.

## Format

The file is UTF-8, with or without a byte order mark, with one
statement per line. Words are separated by spaces or tabs. A `#` at the
start of a line, or after a space or tab, starts a comment that runs to
the end of the line.

Three statements may stand anywhere, inside a section or outside:

- `game th01` and `language en` say which game and language the file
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

- `line KEY TEXT` replaces the text of the unit with TEXT.
- `delete KEY` removes the unit.
- `before KEY` and `after KEY` insert a block of commands before or
  after the unit. The block is the indented lines that follow.
- `image PATH [X Y]` pastes the image at PATH onto the picture that
  the game loads from the data file, with its top left pixel at column
  X and row Y (0 0 when left out). PATH is a PNG file among the game's
  files, usually one of the mod's own, relative to the file that names
  it; it holds no spaces. Transparent pixels of the image keep the
  picture; every other pixel takes the nearest color of the picture's
  palette. Only th01 applies images so far; the other games skip them
  with a warning.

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
with a warning. A data file that has no command of that kind, or that
writes `key` the other way, skips it with a warning too.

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
applied once all assets are loaded. th01's other sections take only
`image` edits, which redraw its pictures. A game that translates only
its strings warns about any other section.

## Several translations

Each mod may carry a `translation.txt`; the game itself carries none.
The game reads every copy, from the lowest priority up. When two
copies replace or delete the same unit, or set the same string, the
later copy wins. The blocks that two copies insert at the same unit
are all added, in the order they were read.

## Mistakes

A mistake never stops the game. Each of these is skipped with a warning
that names the file and line where it was written:

- a line that is not a statement, or a statement with missing words;
- an include of a file that does not exist, or of a file that is being
  read already, which would loop;
- a section for a data file that the game never opens, which usually
  means a mistyped path;
- an edit whose key the data file does not have;
- a block command that the format lacks or the data file does not take,
  or with the wrong numbers;
- a `[strings]` line with a key that the game lacks or that its copy
  gave before, or with other printf arguments than the default text.

## Example

This file translates a little of th01: two labels and one picture.

```
# English text for th01, a small sample.
game th01
language en

[strings]
TITLE_START = Start
TITLE_QUIT  = Quit

[ED3B.GRP]
image images/ED3B.png
```

It replaces the labels of the start and quit rows of the title menu,
and draws images/ED3B.png, which sits next to the file, over the
ending picture ED3B.GRP.
