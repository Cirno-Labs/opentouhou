#pragma once

#include "th02/assets/loaders/ending.h"
#include "th02/assets/loaders/music_room.h"

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/text/translation.h"

// Applies the sections of the translation for the fixed lists of lines,
// the music room comments and the ending text, to their loaded entries.

// Edits each track's comment from music.txt. Lines past
// MUSIC_ROOM_COMMENT_LINES are dropped with a warning.
RESULT TranslatorLists_ApplyMusicRoom(
    const TRANSLATION *translation, const TEXT_FONT *font,
    const ALLOCATOR *allocator, MUSIC_ROOM_ASSETS *music);

// Edits the endings per end1.txt and end2.txt, and both verdict title lists per
// end3.txt. Edits that change an entry count keep the original entries, with a
// warning.
RESULT TranslatorLists_ApplyEnding(
    const TRANSLATION *translation, const TEXT_FONT *font,
    const ALLOCATOR *allocator, ENDING_ASSETS *ending);
