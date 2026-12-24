#pragma once

#include "th10/strings.h"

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

// Holds the number of spell cards and stages whose text the engine
// config can replace. A spell card's number is its number in the score
// file, from 0. The stages are 1 to 6 and the Extra.
#define ENGINE_CONFIG_SPELL_COUNT 110
#define ENGINE_CONFIG_STAGE_COUNT 7

typedef ENGINE_TEXT(ENGINE_CONFIG_SPELL_COUNT, ENGINE_CONFIG_STAGE_COUNT)
    ENGINE_CONFIG_TEXT;

// Holds the engine config, one part per member of the JSON object.
typedef struct {
    ENGINE_CONFIG_GUI_LAYOUT gui_layout;
    ENGINE_CONFIG_TEXT text;
    // "strings" "<name>": the text that replaces each string.
    const char *strings[STRING_COUNT];
} ENGINE_CONFIG;

extern const ENGINE_CONFIG *const g_EngineConfig;

// Loads the engine config from the engine config file of files, as
// EngineFile_Load does, and puts its strings in g_Strings. Call first in
// init.
void EngineConfig_Load(VFS *files);

// Releases the engine config and puts the original's strings back in
// g_Strings. Call last in shutdown.
void EngineConfig_Free(void);

// Returns the name of spell card card, or original when the config does
// not name it.
const char *EngineConfig_GetSpellName(int32_t card, const char *original);
