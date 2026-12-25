#pragma once

#include "core/text/translation.h"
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

// Holds the number of spell cards and stages whose text the engine config
// can replace.
#define ENGINE_CONFIG_SPELL_COUNT 160
#define ENGINE_CONFIG_STAGE_COUNT 9

typedef ENGINE_TEXT(ENGINE_CONFIG_SPELL_COUNT, ENGINE_CONFIG_STAGE_COUNT)
    ENGINE_CONFIG_TEXT;

// Holds the engine config, one part per member of the JSON object.
typedef struct {
    ENGINE_CONFIG_TEXT_LAYOUT text_layout;
    ENGINE_CONFIG_TEXT text;
    NOTE_CONFIG notes; // "notes"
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

// Returns the name of the spell card that character sends at level, or
// original when the config names neither it nor the character's level 0
// card.
const char *EngineConfig_GetSpellName(
    int32_t character, int32_t level, const char *original);
