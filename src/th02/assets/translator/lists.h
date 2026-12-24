#pragma once

#include "th02/assets/loaders/ending.h"
#include "th02/assets/loaders/music_room.h"

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/text/translation.h"

// Applies the sections of translation.txt for the fixed lists of lines,
// the music room comments and the ending text, to their loaded entries.

// Edits the comment lines of each track as the section for music.txt says.
// A comment keeps at most MUSIC_ROOM_COMMENT_LINES lines; the lines past
// them are dropped with a warning.
RESULT TranslatorLists_ApplyMusicRoom(
    const TRANSLATION *translation, const TEXT_FONT *font,
    const ALLOCATOR *allocator, MUSIC_ROOM_ASSETS *music);

// Edits each ending's entries as the sections for end1.txt and end2.txt
// say, and the verdict titles of both as the section for end3.txt says.
// The scenes pick entries by their number, so edits that change how many
// there are keep the original entries, with a warning.
RESULT TranslatorLists_ApplyEnding(
    const TRANSLATION *translation, const TEXT_FONT *font,
    const ALLOCATOR *allocator, ENDING_ASSETS *ending);
