#pragma once

#include "th02/assets/state.h"

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/text/translation.h"

// Applies the translation to the assets once they are all loaded. Each
// kind of data file, such as the dialogue or the music room, has its own
// source file in this directory, which edits it.

// th02 takes these sections, each named by the path that its loader opens.
// (strings.toml is not among them: Strings_Load takes it earlier, before
// any loader starts.) docs/TRANSLATIONS.md explains the words used here,
// such as key, unit, span and box.
//
// - stage<stage>.txt, the dialogue of a stage: a key is "<box>.<line>",
//   one of the two lines of a box.
// - music.txt, the music room: a key is "<track>.<line>", a line of a
//   track's comment.
// - end1.txt and end2.txt, the endings' text, and end3.txt, the verdict
//   titles of both endings: a key is the number of an entry, from 0.
//
// Keys count the units of the data file as the game loaded it, so
// deleting or inserting a unit never shifts the key of another one.
//
// The translator encodes new text with the game's font. A character that
// the font lacks shows as a blank space as wide as a kanji, with a
// warning.
//
// The game picks boxes and entries by their number, so a translation
// cannot change how many there are. A box holds two lines: extra lines
// are dropped with a warning, and a missing line stays blank. When the
// edits of an ending file would change how many entries it has, the
// original entries stay, with a warning.

// Applies translation to assets. Call it once, after every asset is
// loaded. New text goes to allocator. A bad edit is skipped with a
// warning; fails only when new text cannot be built. Does nothing when
// translation is nullptr.
RESULT Translator_Apply(
    const TRANSLATION *translation, const ALLOCATOR *allocator,
    PROGRAM_ASSETS *assets);
