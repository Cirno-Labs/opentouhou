#pragma once

// The high-score screens: the score view of every difficulty, and the
// name entry of a run.

#include "th02/assets/loaders/saves.h"
#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/display/text.h"
#include "th02/scene.h"

#include "core/vfs.h"

typedef struct {
    PATTERN logo[2];
    GFX_COLOR palette[16];
    TEXT_STRING header;
    TEXT_STRING shot_types[3];
} SCORES_ASSETS;

// Marks a clear as Saves_MarkClear does and returns its section index, or
// -1 for a normal clear with continues; a marked clear is saved at the
// next Scores_FlushSaves.
int8_t Scores_MarkClear(uint8_t shot_type, bool extra, uint16_t continues_used);

// Writes HUUHI.DAT to the user files when the high scores changed since the
// last write.
RESULT Scores_FlushSaves(void);

// Loads the score view's header sprites, op_h.rgb palette and text.
RESULT Scores_LoadAssets(
    VFS *files, const ALLOCATOR *allocator, SCORES_ASSETS *out);

// Returns internal_score * 10 + continues with 32-bit wrap; ending scores
// are already in these units.
int32_t Scores_GetMainScore(int32_t internal_score, uint16_t continues);

// Shows the high scores, then begins the title again: for 2000 frames from
// the title's menu, for 350 after a demo, which also begins OP as the title
// would.
extern const SCENE_STRATEGY g_SceneScoreBrowse;

// Runs the name entry after a game over or the ending; a score that does
// not qualify only waits for release and press.
extern const SCENE_STRATEGY g_SceneScoreEntry;

// The high scores, which the entry and marked clears change.
extern const HIGH_SCORES *const g_Scores;
