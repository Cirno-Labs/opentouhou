#pragma once

#include "th05/assets/loaders/music_room.h"
#include "th05/assets/loaders/verdict.h"

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/text/translation.h"

// Applies the sections of translation.txt for the fixed lists of lines,
// the music room comments and the verdict commentary, to their loaded
// entries.

// Edits the comment lines of each track as the sections for
// music/_music<game>.txt say, one file for each game of the music room.
// A comment keeps at most MUSIC_ROOM_COMMENT_LINES lines; the lines past
// them are dropped with a warning.
RESULT TranslatorLists_ApplyMusicRoom(
    const TRANSLATION *translation, const TEXT_FONT *font,
    const ALLOCATOR *allocator, MUSIC_ROOM_ASSETS *music);

// Edits the commentary entries as the section for op/_UDE.TXT says. The
// verdict picks entries by their number, so edits that change how many
// there are keep the original entries, with a warning.
RESULT TranslatorLists_ApplyVerdict(
    const TRANSLATION *translation, const TEXT_FONT *font,
    const ALLOCATOR *allocator, VERDICT_DATA *data);
