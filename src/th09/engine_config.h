#pragma once

#include "th09/strings.h"

#include "core/vfs/types.h"
#include "stg/engine_text.h"
#include "stg/note.h"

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
// config can replace. A spell card's number is its sender's character
// times 10 plus its SPELL_CARD_LEVEL. Story mode has 9 stages.
#define ENGINE_CONFIG_SPELL_COUNT 160
#define ENGINE_CONFIG_STAGE_COUNT 9

typedef ENGINE_TEXT(ENGINE_CONFIG_SPELL_COUNT, ENGINE_CONFIG_STAGE_COUNT)
    ENGINE_CONFIG_TEXT;

// Holds the engine config, one part per member of the JSON object.
typedef struct {
    ENGINE_CONFIG_TEXT_LAYOUT text_layout;
    ENGINE_CONFIG_TEXT text;
    // "strings" "<name>": the text that replaces each string.
    const char *strings[STRING_COUNT];
    NOTE_CONFIG notes; // "notes"
} ENGINE_CONFIG;

extern const ENGINE_CONFIG *const g_EngineConfig;

// Loads the engine config from the engine config file of files, as
// EngineFile_Load does, and puts its strings in g_Strings. Call first in
// init.
void EngineConfig_Load(VFS *files);

// Releases the engine config and puts the original's strings back in
// g_Strings. Call last in shutdown.
void EngineConfig_Free(void);

// Returns the name of the spell card that character sends at level, or
// original when the config names neither it nor the character's level 0
// card.
const char *EngineConfig_GetSpellName(
    int32_t character, int32_t level, const char *original);
