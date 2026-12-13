#pragma once

#include "th09/strings.h"

#include "core/vfs/types.h"
#include "stg/engine_text.h"

// Holds the engine config, which the engine config file among the game's
// files sets (core/engine_file.h): layout options, and the text that
// replaces the original's.

// Holds "text_layout": how anm text lays out.
typedef struct {
    bool byte_grid_advance; // plain text advances on the CP932 byte grid
    // Other text measures at the font width scaled by the sprite's;
    // without it, it measures at the font width.
    bool measure_at_sprite_scale;
} ENGINE_CONFIG_TEXT_LAYOUT;

// Holds the number of spell cards and stages whose text the engine
// config can replace. th09 numbers no spell card, so its one entry only
// keeps the array valid; story mode has 9 stages.
#define ENGINE_CONFIG_SPELL_COUNT 1
#define ENGINE_CONFIG_STAGE_COUNT 9

typedef ENGINE_TEXT(
    STRING_COUNT, ENGINE_CONFIG_SPELL_COUNT,
    ENGINE_CONFIG_STAGE_COUNT) ENGINE_CONFIG_TEXT;

// Holds the engine config, one part per member of the JSON object.
typedef struct {
    ENGINE_CONFIG_TEXT_LAYOUT text_layout;
    ENGINE_CONFIG_TEXT text;
} ENGINE_CONFIG;

extern const ENGINE_CONFIG *const g_EngineConfig;

// Loads the engine config from the engine config file of files, as
// EngineFile_Load does, and puts its strings in g_Strings. Call first in
// init.
void EngineConfig_Load(VFS *files);

// Releases the engine config and puts the original's strings back in
// g_Strings. Call last in shutdown.
void EngineConfig_Free(void);
