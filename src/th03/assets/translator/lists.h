#pragma once

#include "th03/assets/loaders/music_room.h"
#include "th03/assets/loaders/winner.h"

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/text/translation.h"

// Applies the sections of the translation for the fixed lists of lines,
// the music room comments and the winner messages, to their loaded
// entries.

// Edits the comment lines of each track as the section for MUSIC.TXT says.
// A comment keeps at most MUSIC_ROOM_COMMENT_LINES lines; the lines past
// them are dropped with a warning.
RESULT TranslatorLists_ApplyMusicRoom(
    const TRANSLATION *translation, const TEXT_FONT *font,
    const ALLOCATOR *allocator, MUSIC_ROOM_ASSETS *music);

// Edits the lines of each winner message as the sections for
// @<character>TX.TXT say. A message keeps at most its three lines; the
// lines past them are dropped with a warning.
RESULT TranslatorLists_ApplyWinner(
    const TRANSLATION *translation, const TEXT_FONT *font,
    const ALLOCATOR *allocator, WINNER_ASSETS *winner);
