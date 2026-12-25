#pragma once

#include "th05/assets/state.h"

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/text/translation.h"

// Applies the translation to the assets once they are all loaded. Each
// kind of data file, such as the dialogue or the music room, has its own
// source file in this directory, which edits it.

// th05 takes these sections, each named by the path that its loader opens.
// (strings.toml is not among them: Strings_Load takes it earlier, before
// any loader starts.) docs/TRANSLATIONS.md explains the words used here,
// such as key, unit, span and box.
//
// - op/_ED<ending><character>.TXT, the endings: a key is the number of a
//   span of the script, from 0. A span ends where the script breaks the
//   line, starts a new box, or ends.
// - main/_DM0<stage>.TX2, main/_DM08.TX2 and main/_DM09.TX2, the dialogue:
//   a key is "<character>.<box>.<line>", the character whose script it is,
//   the box of that script and the line within that box, all from 0. Each
//   file holds the scripts of all four characters.
// - music/_music<game>.txt, the music room: a key is "<track>.<line>", a
//   line of a track's comment.
// - op/_UDE.TXT, the verdict: a key is the number of a commentary entry.
// - main/ST0<stage>.STD, the stage scripts: a key is the number of a
//   title, 0 for the stage's, 1 for its song's and 2 for its boss's song's.
//
// Keys count the units of the data file as the game loaded it, so
// deleting or inserting a unit never shifts the key of another one.
//
// The translator encodes new text with the game's font. A character
// that the font lacks shows as a blank space as wide as a kanji,
// with a warning.
//
// In the scripts, "box" in an inserted block waits for a key and
// starts a new box, and "\n" in text breaks the line. Of the game's own
// commands, a block may add only those that shape text: color, gaiji,
// delay and key, where the script has them, written as "color 3".
// docs/TRANSLATIONS.md lists them per game.

// Applies translation to assets. Call it once, after every asset is
// loaded. New text and commands go to allocator. A bad edit is skipped
// with a warning; fails only when new text cannot be built. Does nothing
// when translation is nullptr.
RESULT Translator_Apply(
    const TRANSLATION *translation, const ALLOCATOR *allocator,
    PROGRAM_ASSETS *assets);
