#pragma once

#include "th02/assets/state.h"

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/text/translation.h"

// Applies the translation to the loaded assets. Each kind of data file
// has its own source file in this directory.

// th02 takes these sections, named by the paths their loaders open.
// docs/TRANSLATIONS.md defines key, unit, span and box.
//
// - stage<stage>.txt, the dialogue of a stage: a key is "<box>.<line>",
//   one of the two lines of a box.
// - music.txt, the music room: a key is "<track>.<line>", a line of a
//   track's comment.
// - end1.txt and end2.txt, the endings' text, and end3.txt, the verdict
//   titles of both endings: a key is the number of an entry, from 0.

// Applies the translation once, after every asset is loaded; new text comes
// from allocator. A bad edit is skipped with a warning, and the call fails
// only when new text cannot be built. A null translation does nothing.
RESULT Translator_Apply(
    const TRANSLATION *translation, const ALLOCATOR *allocator,
    PROGRAM_ASSETS *assets);
