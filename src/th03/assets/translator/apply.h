#pragma once

#include "th03/assets/state.h"

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/text/translation.h"

// Applies the translation to the assets once they are all loaded. Each
// kind of data file, such as the dialogue or the music room, has its own
// source file in this directory, which edits it.

// th03 takes these sections, each named by the path that its loader opens.
// (strings.toml is not among them: Strings_Load takes it earlier, before
// any loader starts.) docs/TRANSLATIONS.md explains the words used here,
// such as key, unit, span and box.
//
// - @<character>DM0.TXT and @<character>DM1.TXT, the dialogue, and
//   @<character>ED.TXT and @99ED.TXT, the endings: a key is the number of
//   a span of the script, from 0. A span ends where the script breaks the
//   line, starts a new box, clears the text or the screen, or ends.
// - MUSIC.TXT, the music room: a key is "<track>.<line>", a line of a
//   track's comment.
// - @<character>TX.TXT, the winner messages: a key is "<message>.<line>",
//   a line of one of the character's messages.

// Applies the translation to the assets. A bad edit is skipped with a
// warning, and the call fails only when new text cannot be built. Does
// nothing when translation is nullptr. Call it once, after every asset is
// loaded. New text and commands come from allocator.
RESULT Translator_Apply(
    const TRANSLATION *translation, const ALLOCATOR *allocator,
    PROGRAM_ASSETS *assets);
