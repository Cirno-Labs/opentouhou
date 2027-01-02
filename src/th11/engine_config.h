#pragma once

#include "core/text/translation.h"
#include "core/vfs/types.h"
#include "stg/engine_text.h"

// Holds the engine config, which the engine config file among the game's
// files sets (core/engine_file.h): layout options, and the text that
// replaces the original's.

// Holds "gui_layout": how the gui draws.
typedef struct {
    // The boss's dialogue lines start where the player's do.
    bool enemy_lines_left;
} ENGINE_CONFIG_GUI_LAYOUT;

// Holds "scores_layout": how the player data draws.
typedef struct {
    // The spell card rows start at the left of their line, not centered.
    bool spell_rows_left;
} ENGINE_CONFIG_SCORES_LAYOUT;

// Holds "text_layout": the fonts of the ANM text.
typedef struct {
    // Draws the small fonts, those of the dialogue's ruby, 22 px regular
    // instead of 15 px bold, as the Latin translations' font rule does.
    bool latin_small_fonts;
} ENGINE_CONFIG_TEXT_LAYOUT;

// Counts the spell cards whose text the engine config can replace: every
// card of the saved spell records, SPELL_CARD_COUNT in saves.h.
#define ENGINE_CONFIG_SPELL_COUNT 175
// Counts the stages whose name the engine config can replace: 1 to 6 and
// the Extra, STAGE_COUNT in stage.h less the debug stage.
#define ENGINE_CONFIG_STAGE_COUNT 7

typedef ENGINE_TEXT(ENGINE_CONFIG_SPELL_COUNT, ENGINE_CONFIG_STAGE_COUNT)
    ENGINE_CONFIG_TEXT;

// Holds the engine config, one part per member of the JSON object.
typedef struct {
    ENGINE_CONFIG_GUI_LAYOUT gui_layout;
    ENGINE_CONFIG_SCORES_LAYOUT scores_layout;
    ENGINE_CONFIG_TEXT_LAYOUT text_layout;
    ENGINE_CONFIG_TEXT text;
} ENGINE_CONFIG;

extern const ENGINE_CONFIG *const g_EngineConfig;

// Loads the engine config from the engine config file of files, as
// EngineFile_Load does. Call first in init.
void EngineConfig_Load(VFS *files);

// Reads the table files of translation over the engine config, as
// docs/TRANSLATIONS.md describes for the game. translation may be nullptr.
void EngineConfig_ApplyTranslation(const TRANSLATION *translation);

// Releases the engine config. Call last in shutdown.
void EngineConfig_Free(void);

// Returns the name of spell card card, or else that of the nearest
// card below it down to base, the card its script names before the
// difficulty. The config names the cards of a script that share one
// name once, by the lowest of them. Returns original when the config
// names none.
const char *EngineConfig_GetSpellName(
    int32_t card, int32_t base, const char *original);
