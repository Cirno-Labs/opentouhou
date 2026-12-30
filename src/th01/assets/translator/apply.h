#pragma once

#include "th01/assets/state.h"

#include "core/base/result.h"

// Applies the translation to the assets once they are all loaded.

// th01 takes the images of its PI pictures and of the HUD's mask, named by
// the paths their loaders open; each pastes a PNG onto the picture.
//
// - REIIDEN2.grp, REIIDEN3.grp and op_win.grp: the title screen and menu.
// - GAME_O.GRP: the game over screen behind the name entry.
// - CLEAR3.GRP: the bonus total after each boss.
// - ED1A.GRP to ED5C.GRP, ENDB_A.GRP, ENDB_B.GRP and ENDM_A.GRP: the endings.
// - The stage backgrounds that the STAGE?.DAT files name, such as ST0.GRP.
// - MASK.GRF: the HUD's labels, white on black.

// Applies the images once, after every asset is loaded. A bad image is
// skipped with a warning.
RESULT Translator_Apply(PROGRAM_ASSETS *assets);
