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
    // Other text measures at the font width scaled by the sprite's and
    // advances by its cells; without it, it measures at the font width and
    // advances by whole pixel pairs.
    bool measure_at_sprite_scale;
} ENGINE_CONFIG_TEXT_LAYOUT;

// Holds "gui_layout": how the gui draws.
typedef struct {
    bool redraw_hud; // the whole HUD draws every frame
    // The Full Power and spell bonus notices center their text on the
    // original's text.
    bool center_notices;
    // The stage clear table starts left of x 200 by 8 pixels a byte of
    // the Clear line's format.
    bool align_stage_clear;
} ENGINE_CONFIG_GUI_LAYOUT;

// Holds the number of spell cards and stages whose text the engine
// config can replace.
#define ENGINE_CONFIG_SPELL_COUNT 222
#define ENGINE_CONFIG_STAGE_COUNT 9

typedef ENGINE_TEXT(ENGINE_CONFIG_SPELL_COUNT, ENGINE_CONFIG_STAGE_COUNT)
    ENGINE_CONFIG_TEXT;

// Holds the engine config, one part per member of the JSON object.
typedef struct {
    ENGINE_CONFIG_TEXT_LAYOUT text_layout;
    ENGINE_CONFIG_GUI_LAYOUT gui_layout;
    NOTE_CONFIG notes; // "notes"
    ENGINE_CONFIG_TEXT text;
} ENGINE_CONFIG;

extern const ENGINE_CONFIG *const g_EngineConfig;

// Returns the name of spell card card that the engine config gives, or
// original where it gives none or card is out of range.
const char *EngineConfig_GetSpellName(int32_t card, const char *original);

// Returns the owner of spell card card that the engine config gives, or
// original where it gives none or card is out of range.
const char *EngineConfig_GetSpellOwner(int32_t card, const char *original);

// Returns line line of the comment of spell card card that the engine
// config gives, or original where it gives none or card or line is out of
// range.
const char *EngineConfig_GetSpellComment(
    int32_t card, int32_t line, const char *original);

// Loads the engine config from the engine config file of files, as
// EngineFile_Load does. Call first in init.
void EngineConfig_Load(VFS *files);

// Reads the table files of translation over the engine config, as
// docs/TRANSLATIONS.md describes for the game. translation may be nullptr.
void EngineConfig_ApplyTranslation(const TRANSLATION *translation);

// Releases the engine config. Call last in shutdown.
void EngineConfig_Free(void);
