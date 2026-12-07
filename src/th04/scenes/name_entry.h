#pragma once

#include "th04/assets/loaders/fonts.h"
#include "th04/assets/loaders/name_entry.h"
#include "th04/input.h"
#include "th04/scene.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

// Borrows assets and gaiji until End. Requires
// active MAINE Audio/HighScores owners. The parent owns the entry delay.
void NameEntry_Begin(
    const NAME_ENTRY_ASSETS *assets, const TEXT_GLYPH gaiji[256]);

// Drains ready work through the next original wait or completion. Saves the
// partial name on Cancel and saves unranked entries before acknowledgement.
// Skips individual unowned numeral lookups after WORD scaling; preserves
// owned aliases and stored bytes. Retains preceding effects on failure and
// permits only End. The parent services resident audio time.
RESULT NameEntry_Update(const INPUT_SAMPLE *sample, bool *complete);
void NameEntry_End(void);

// Runs the name entry on the shared input latch. Then, after Extra,
// blacks out the palette and opens the congratulations; after a score
// ending, opens the verdict; otherwise fades the song and returns to OP.
extern const SCENE_STRATEGY g_SceneNameEntry;
