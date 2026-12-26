#pragma once

#include "th01/assets/state.h"

#include "core/base/result.h"

// Applies the translation to the assets once they are all loaded.

// th01 takes the sections of its PI pictures, named by the paths their
// loaders open; each takes only image edits, pasting a PNG onto the picture.
//
// - REIIDEN2.grp, REIIDEN3.grp and op_win.grp: the title screen and menu.
// - GAME_O.GRP: the game over screen behind the name entry.
// - ED1A.GRP to ED5C.GRP, ENDB_A.GRP, ENDB_B.GRP and ENDM_A.GRP: the endings.
// - The stage backgrounds that the STAGE?.DAT files name, such as ST0.GRP.

// Applies the image edits once, after every asset is loaded. A bad edit is
// skipped with a warning; a null translation does nothing.
RESULT Translator_Apply(PROGRAM_ASSETS *assets);
