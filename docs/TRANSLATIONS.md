# Translations

A translation puts a game's text into another language without
touching the original data files. It is a set of TOML files that a mod
ships among the game's files. At startup the game reads them and edits
the text of the assets that it has loaded from the original files. This
document describes those files and the words used for their parts.
[ARCHITECTURE.md](ARCHITECTURE.md#translations) describes where the
code reads and applies them.

## Words

These words name the parts of a translation and of the data files that
it edits. [Glossary](glossary.md) lists them too.

- **Data file**: a file of the original game that holds text, such as
  a dialogue script or the music room comments. A data file is named by
  the path that the game's loader opens, such as `op/_music.txt`.
- **Section**: the edits of one data file: its text file.
- **Unit**: the smallest piece of a data file that a translation can
  change: a span of a script, a line of a dialogue box, or a line of an
  entry. Script, span, box and entry are described below.
- **Key**: the name of one unit, such as `4` or `0.2`: one or more
  numbers joined by dots, each counted from 0. What the numbers count
  depends on the data file. Each game's
  `src/thNN/assets/translator/apply.h` lists its data files and the
  shape of their keys.
- **Edit**: one value of a section. It replaces the text of a unit,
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
  dialogue key puts the character first: `1.2.1`. In the dialogue of
  th06 to th10, a key names the script, the time in it, the box at that
  time and the line: `0.120.1.0` is the first line of the second box at
  time 120 of script 0. th11 keys its dialogue as th10 does. In th11, a
  dialogue script that the edits change loses its text offsets. In
  their endings, `N.I` is line I of the text that replaces the block of
  lines starting at line N. In the other scripts, a span's key is its
  number in the script. th02's dialogue is not a script: it is a list
  of boxes, each of two lines. Extra lines are dropped with a warning,
  and a missing line stays blank.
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
| th06 to th10 | `<script>.<time>.<box>.<line>` | `<block>.<line>`; th10 as dialogue | `<track>.<line>` | spell cards, stage titles: entry |
| th095 | none | none | `<track>.<line>` | spell cards, missions, failed menu labels: entry |

## Files

A translation is made of these files, each optional:

- `strings.toml`, at the root of the game's files: the game's own text
  (see Strings below).
- `images/<path>.png`: the image to paste onto the picture that the
  game loads from the data file at `<path>` (see Images below).
- `msg/<name>.toml`, `end/<name>.toml` and `text/<name>.toml`: the
  edits of one data file each, its section. A text file belongs to the
  data file whose name, without its folder and extension, is `<name>`:
  `msg/_DM00.toml` edits `main/_DM00.TXT`, and `end/_ED000.toml` edits
  `op/_ED000.TXT`. Case does not matter. The folder only sorts the
  files: dialogue in `msg`, endings in `end` and the rest in `text`.
- `anm/<name>.toml`, in th06 to th11: the edits of the ANM file
  `<name>.anm`, wherever it lies (see ANM files below).
- any other `*.toml` at the root: a table file (see below).

Each file is TOML 1.0 in UTF-8, without the parts that a translation
has no use for: arrays in arrays, arrays of tables and dates. Floats
are only for ANM files; elsewhere they are skipped with a warning.
A file that is not TOML is skipped whole with a warning. A string
holds its text exactly as written, spaces at either end included. In
a basic string (`"..."`) TOML's escapes apply, such as `\n` for a line
break and `\"` for a quote; a literal string (`'...'`) takes every
character as written.

### Text files

A text file holds up to three tables, each of which maps keys to
values:

- `[lines]` replaces the text of each unit it names. A string is the
  new text, and `""` makes the unit blank. `false` deletes the unit. A
  list is the new text, its first string, followed by a block (see
  below) whose commands come after the text, as part of the unit. In a
  script, that is how a color change goes into the middle of a span; in
  a list of lines, each further string adds one more line.
- `[before]` inserts a block before the unit.
- `[after]` inserts a block after the unit.
- `[names]` replaces the text of a nameplate, in the dialogue of a
  game whose boxes have one (th06 to th10). Its key is the key of the
  box's first line, and its value is a string.

A key with a dot is quoted, `"0.1" = "Hello"`; a key of one number may
stand bare, `4 = "Hello"`.

A file whose units are lines of numbered entries, such as the music
room's comments, may give each entry a table of its own instead: in
`[N]`, `title` is line `N.0` and `rows.M` is line `N.M`, and each takes
what `[lines]` takes. These two files say the same:

```toml
[3]
title = "No.4  <Bad Apple!!>"
rows.2 = " <FM version>"
```

```toml
[lines]
"3.0" = "No.4  <Bad Apple!!>"
"3.2" = " <FM version>"
```

A block is a string, or a list of strings and commands:

- a string adds its text. In a script, write `\n` in it to break the
  line.
- `{box = true}` waits for a key and starts a new box.
- `{color = N}` draws the text after it in color N.
- `{gaiji = N}` draws gaiji character N.
- `{delay = N}` waits N frames.
- `{key = true}` waits for a key. `{key = N}` waits for a key, but at
  most N frames; `{key = 0}` waits as long as it takes.

In th06 to th10, `[lines]` takes only text and `false`; `[before]`
and `[after]` take nothing.

These are all the commands a block may hold; any other is skipped with
a warning. Pictures, faces, music and fades stay as the original has
them. Each kind of script takes only the commands it has, and writes
`key` in one of the two ways; any other is skipped with a warning:

| Game | Cutscenes and endings | Dialogue |
|---|---|---|
| th03 | `color`, `delay`, `key = true` | as cutscenes |
| th04 | `color`, `gaiji`, `delay`, `key = N` | `gaiji`, `key = N` |
| th05 | `color`, `gaiji`, `delay`, `key = N` | `gaiji`, `key = true` |

### Images

A PC-98 game (th01 to th05) pastes `images/<path>.png` onto the picture
that it loads from the data file at `<path>`, the path that the game's
loader opens. `images/op/GAMEFT.BFT.png` lies over `op/GAMEFT.BFT`, and
`images/op/slb1.pi.png` over `op/slb1.pi`. Case does not matter, and
`\` counts as `/`.

The image covers the whole file, at its size. A file of several images
(a CDG, CD2 or BFT file, or the gaiji of `ZUN.COM`) is one sheet: its
images side by side, left to right in file order, as tall as one image.
An image of another size is skipped with a warning.

In th01 to th05, every patch's image of a picture is pasted, from the
lowest patch of the load order up, so a translation's image goes over
those of the patches it needs. A patch with the pictures' text painted
out can lie under a translation: a pixel that the translation keeps
shows that patch's, and one that both keep shows the original's.

Each pixel of the image does one of three things:

- A pixel with alpha below 128 keeps the picture's pixel.
- An opaque `#FF00FF` makes the pixel transparent, which erases text
  wider than its translation. A PI picture, or a CDG file without an
  alpha plane, has no transparency and keeps its pixel, with one
  warning for the file.
- Any other opaque pixel takes the nearest color of the palette that
  the game draws the picture with.

In th01, the comment of `Translator_Apply` in
`assets/translator/apply.h` lists the pictures that take images; in
th02 to th05 every picture with text takes them.

In th01, th02, th04 and th05, the sprite sheets that the original
compiles into its programs are built into the port, as
`src/<game>/sprites/*.bmp`. Each takes `images/<name>.bmp.png` like a
data file, such as `images/pointnum.bmp.png`, as one sheet at the BMP's
size. A pixel with alpha below 128 keeps the sheet's pixel. Any other
pixel draws if its red, green and blue are all 128 or above; a darker
one, `#FF00FF` included, stays empty.

In th06 a picture of the patch replaces the whole file of its name. In
th07 to th11 a PNG named like an image that an ANM file embeds, such
as `data/ascii/ascii.png`, lies over that image sprite by sprite. Each
patch's PNG lies over the ones below it, and a fully clear sprite keeps
their pixels.

### ANM files

A patch may carry a whole ANM file, which replaces the game's own, or
`anm/<name>.toml`, which lists what changes in the highest patch's copy
or else the game's. Sprites and scripts are
counted from 0 in file order, across all the file's entries, and
instructions from 0 within their script:

```toml
[sprites]
12 = [0, 64, 256, 16]          # x, y, width and height

[scripts]
"3.5" = [-0.5, 2]              # the arguments of instruction 5 of script 3
"3.6" = {time = 30, op = 9}    # its time and opcode; its arguments stay
"3.7" = false                  # deletes the instruction
"3.8" = {op = 1, args = []}    # adds an instruction past the script's end

[images]
0 = {width = 512, height = 256, path = "anm/text0.png"}

[pieces]
1 = [{path = "anm/front-1-0.png", x = 64, y = 240}]
```

An integer argument is a 32-bit integer, a float one a 32-bit float.
The fields of an instruction are `time`, `op`, `mask` (from th07 on)
and `args`; an edit changes those it names and keeps the others.
Instructions numbered past the end of a script add new ones, in order;
they need `op`, and the fields they leave out are 0. An entry of
`[images]` sets the size of the entry (`width` and `height`); `path`,
from th07 on, replaces the image that the entry embeds with that PNG
among the game's files, at the PNG's size and in the image's format.
An entry of `[pieces]` lists PNGs among the game's files that are
written over the entry's image, in order, each with its top left corner
at `x` and `y` (0 when left out): every pixel as it is, converted to
the image's format, clear ones too. An entry that embeds no image, as
in th06, gets the image of its files embedded first, as the game would
load them. Each patch's edits replace those of the patches below it,
unit by unit, and field by field in an instruction; pieces add up, the
lowest patch's first. A piece's PNG, like any file of a patch, comes
from the highest patch that has its path, so each patch of a stack
keeps its pieces under paths of its own. The pictures of Images above
then lie over the edited file.

### Table files

A game whose text sits in a table rather than in a data file reads a
table file of the root, such as `music.toml`. Each value is the text
of the unit that its whole dotted key names; an integer or a boolean
is kept as its text. A game that reads such a file names it in its
`apply.h`; th06 to th10 name them in `engine_config.h`:

- `spells.toml`: `N` names spell card N, counted from 0; th09 counts
  character × 10 + level, and th095 level × 10 + scene. th08 gives each
  card a table with `name` and `owner`, and its comment in `rows.1` and
  `rows.2`.
- `music.toml`: a table per track, counted from 1, with `title` and
  `rows.M`, the rows of its comment.
- `stages.toml` (th06): `N` names stage N, counted from 1.
- `missions.toml` (th095): `L.S.N` is line N of the mission of scene S
  of level L, each counted from 0, on the scene select. Level 98 holds
  the select's own messages, such as the one for a locked level. The
  faces and norms stay those of `mission.msg`.
- `help.toml` (th095): `N.M` is line M of label N of the failed menu,
  each counted from 0. N counts the labels within their group. The game
  prints the lines as printf does, so `%%` shows as `%`.
- `notes.toml`: where and how translator notes show, the part of a line
  from U+0014 on. Its keys are the fields of `NOTE_CONFIG` in
  `stg/note.h`; `font` and `valign` take a text, the others a number.
- `layout.toml`: `latin = true` lays the screens out for Latin
  letters; `font` names the font that draws the text, one of a patch's
  font files.

The text of their dialogue and endings keeps thpatch's markup, such as
the ruby `<ruby$base$top>`, and its translator notes. `strings.toml`
takes plain text, except in th10, which draws markup there too.

## Strings

`strings.toml` holds the game's own text, such as the labels of its
menus: one key per string. The keys are the `STRING` ids in
`src/thNN/strings.h`, in any case; that file also holds each default
text. A table groups the ids that share a first word: its name and each
key in it, joined by `_`, make the id. Tables go one level deep:

```toml
pause = "Pause"

[music]
room_track_10 = "   Angel Legend"
room_track_12 = "Until the Moment I Fall"
```

gives `PAUSE`, `MUSIC_ROOM_TRACK_10` and `MUSIC_ROOM_TRACK_12`.

A key that the game lacks, or a text that takes other printf
arguments than the default text (`%d`, `%s` and the like), is skipped
with a warning.

Loaders copy strings into their assets while they load, so this file
cannot wait until loading is done like the others. The game takes its
strings before any loader runs. Every other file is applied once all
assets are loaded.

## Several translations

Each mod may carry its own copy of each file; the game itself carries
none. The game reads every copy, from the lowest priority up, and a
later copy wins key by key: each key it gives replaces the same key
of the copies below, and each key it lacks falls through to them.

## thcrap patches

The games never read thcrap patches. The patch server,
opentouhou-patches-server, turns each thpatch language into one patch
in the format above, named `lang_` and its code (`lang_en`, `lang_de`,
`lang_pt-br`, ...). The fonts go in one shared patch, `latin`, which the
Latin-script languages need.

The server keeps these folders at <https://patches.opentouhou.org/>:

- `newest/` is rebuilt whenever thpatch or our translations change.
  It holds a folder per game, such as `newest/th06/`, with each patch
  for that game as `<name>.zip` and a copy of its `patch.ini` beside it
  as `<name>.ini`. The front page lists them.
- A pinned copy of `newest/`, named by its date and a short hash, such
  as `20260711-a3f9c1/`, with the same game folders and `thcrap/`, the
  thcrap patches it was built from. The replay cases use it
  ([REPLAY.md](REPLAY.md)).

Each zip is flat: `patch.ini`, `credits.txt` and the files at the top
of the patch at its root, and the game's own folder, such as `th06/`.
A zip holds no other game's files.

The games read the patches folder as `patches/<game>/<name>.zip`, the
zip as it is, or as a folder `patches/<game>/<name>/` with the same
files, which is easier while writing a patch; a zip wins over a folder
of the same name. To install a patch by hand, download its zip from
`newest/<game>/` into `patches/<game>/`.

`othpatch <code>` downloads `lang_<code>.zip` for each game that it
updates, and `latin.zip` when the patch needs it, into
`patches/<game>/`, and keeps the zips packed. It notes each zip's date
and size in `<name>.stamp` beside it, and downloads it again only when
those change.

The imported packs, by code: aeb, ar, ar-gulf, ar-lb, ar-lol, arz, az,
bg, ca, ce, cs, de, de-bing, de-flandoor, de-lol, el, en, en-4kids,
en-alt, en-arr, en-ca, en-deepl, en-gb, en-google, en-literal, en-lol,
en-preta, en-yoda, eo, es, es-419, es-ar, es-ar-ba, es-ecuador,
es-hourai, es-ht, es-lol, es-mx, es-neu, es-peru, es-ve, es-ve-lol, fa,
fi, fr, fr-lol, fr-qc-fo, ga, gl, gsw, he, hi, hr, hu, id, it, ithkuil,
jv, ka, ko, ku, ky, la, lb, mk, mn, ms, ms-jawi, ms-simple, nb, nl, nn,
pl, pl-alt, pl-tvp, pnb, pt, pt-br, pt-br-lol, qu, ro, ru, ru-hepburn,
ru-latin, ru-prereform, sah, sco, sr-literal, sv, th, tl, tokipona, tr
and tr-lol. `othpatch --list` shows the ones for each game.

These packs are not imported:

- ja and ja-furigana: ja is the original game's own language.
- sr: it needs `nmglc/twenty_four_hour_clock`, a patch that thpatch
  does not have.
- The packs with no files for th06 to th10.

## Mistakes

A mistake never stops the game. Each of these is skipped with a warning
that names the file and line where it was written:

- a file that is not TOML, whole;
- a value of the wrong shape, such as a number where a text goes, a
  table that a text file does not take, or an image without a `path`;
- a text file for a data file that the game never opens, which usually
  means a mistyped name;
- an edit whose key the data file does not have;
- a block command that the format lacks or the script does not take,
  or with the wrong numbers;
- a string with a key that the game lacks, or with other printf
  arguments than the default text.

In th01-th05, letters that CP932 lacks from Latin-1, Latin
Extended-A, the Romanian comma-below letters, Ə and ə, and the euro
sign draw from a bundled fallback font, 8 pixels wide. Any other
character that the game's font lacks is not skipped: it shows as a
blank space as wide as a kanji, with a warning.

## Example

These files translate a little of th04. The music room takes a table
per track, the dialogue key is `<box>.<line>` and the ending key the
number of a span.

`strings.toml`:

```toml
[main]
menu_help_start = "Start the game"
```

`text/_music.toml`:

```toml
[0]
rows.1 = "A cheerful tune for the title screen."
rows.5 = false
```

`msg/_DM00.toml`:

```toml
[lines]
"0.0" = "So this is the dream world?"

[before]
"3.0" = [{gaiji = 2}]  # a game command: draw gaiji 2

[after]
"0.1" = [{box = true}, "It looks just like home."]  # a new box
```

`end/_ED000.toml`:

```toml
[lines]
4 = "And so the dream came to an end."
5 = ["It was all a", {color = 2}, " dream", {color = 1}, "."]
```

The strings file replaces the help line of the main menu's start row.
The music room file replaces the second line of the first track's
comment and removes its sixth line. The dialogue file replaces the
first line of the first box, draws gaiji 2 before the first line of
the fourth box, and adds a new box after the second line of the first.
The ending file replaces the fifth span, and the sixth with text whose
last word is drawn in color 2.
