#pragma once

#include "core/text/translation.h"
#include "core/vfs/types.h"
#include "stg/engine_text.h"
#include "stg/note.h"

// Holds the engine config, which the engine config file among the game's
// files sets (core/engine_file.h): layout options, and the text that
// replaces the original's.

// Names where a text row of the gui puts its text.
typedef enum {
    ENGINE_CONFIG_ALIGN_RIGHT,
    ENGINE_CONFIG_ALIGN_LEFT,
} ENGINE_CONFIG_ALIGN;

// Holds "text_layout": how anm text lays out.
typedef struct {
    bool byte_grid_advance; // plain text advances on the CP932 byte grid
    // Other text measures at the font width scaled by the sprite's and
    // advances by its cells; without it, it measures at the font width and
    // advances by whole pixel pairs.
    bool measure_at_sprite_scale;
} ENGINE_CONFIG_TEXT_LAYOUT;

// Holds "gui_layout": how the gui lays its text out.
typedef struct {
    bool nameplates_reversed; // the nameplates draw last line first
    int32_t nameplate_align; // a ENGINE_CONFIG_ALIGN
    // The Border notices center their text on the original's text.
    bool center_notices;
} ENGINE_CONFIG_GUI_LAYOUT;

// Holds "bonus_layout": how the stage clear table lays its title out.
typedef struct {
    bool center_title; // the title centers on the table
} ENGINE_CONFIG_BONUS_LAYOUT;

// Holds the number of spell cards and stages whose text the engine
// config can replace.
#define ENGINE_CONFIG_SPELL_COUNT 141
#define ENGINE_CONFIG_STAGE_COUNT 8

typedef ENGINE_TEXT(ENGINE_CONFIG_SPELL_COUNT, ENGINE_CONFIG_STAGE_COUNT)
    ENGINE_CONFIG_TEXT;

// Holds the engine config, one part per member of the JSON object.
typedef struct {
    ENGINE_CONFIG_TEXT_LAYOUT text_layout;
    ENGINE_CONFIG_GUI_LAYOUT gui_layout;
    ENGINE_CONFIG_BONUS_LAYOUT bonus_layout;
    NOTE_CONFIG notes; // "notes"
    ENGINE_CONFIG_TEXT text;
} ENGINE_CONFIG;

extern const ENGINE_CONFIG *const g_EngineConfig;

// Returns the name of spell card card that the engine config gives, or
// original where it gives none or card is out of range.
const char *EngineConfig_GetSpellName(int32_t card, const char *original);

// Loads the engine config from the engine config file of files, as
// EngineFile_Load does. Call first in init.
void EngineConfig_Load(VFS *files);

// Reads the table files of translation over the engine config, as
// docs/TRANSLATIONS.md describes for the game. translation may be nullptr.
void EngineConfig_ApplyTranslation(const TRANSLATION *translation);

// Releases the engine config. Call last in shutdown.
void EngineConfig_Free(void);
