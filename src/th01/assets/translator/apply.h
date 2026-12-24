#pragma once

#include "th01/assets/state.h"

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/text/translation.h"
#include "core/vfs.h"

// Applies translation.txt to the assets once they are all loaded.

// th01 takes the sections of its PI pictures, each named by the path that
// its loader opens. ([strings] is not among them: Strings_Translate
// applies it earlier, before any loader starts.) docs/TRANSLATIONS.md
// explains the words used here.
//
// - REIIDEN2.grp, REIIDEN3.grp and op_win.grp: the title screen, the
//   title revealed, and the window behind its menu.
// - GAME_O.GRP: the game over screen behind the name entry.
// - ED1A.GRP to ED5C.GRP, ENDB_A.GRP, ENDB_B.GRP and ENDM_A.GRP: the
//   ending sheets.
// - The stage backgrounds that the STAGE?.DAT files name, such as
//   ST0.GRP.
//
// These sections take only image edits: each pastes a PNG file onto the
// picture, at the position that the edit gives.

// Applies translation to assets. Call it once, after every asset is
// loaded. The images come from files; allocator holds each one while it
// is pasted. A bad edit is skipped with a warning. Does nothing when
// translation is nullptr.
RESULT Translator_Apply(
    const TRANSLATION *translation, VFS *files, const ALLOCATOR *allocator,
    PROGRAM_ASSETS *assets);
