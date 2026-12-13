#pragma once

#include "th06/strings.h"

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

// Names where the scores put the shot type names in their rows.
typedef enum {
    ENGINE_CONFIG_SHOT_NAME_CENTER,
    ENGINE_CONFIG_SHOT_NAME_LEFT,
} ENGINE_CONFIG_SHOT_NAME_ALIGN;

// Holds "text_layout": how anm text lays out.
typedef struct {
    bool byte_grid_advance; // plain text advances on the CP932 byte grid
    // The GDI surface that a row draws on, from 640 to 1024 pixels wide.
    int32_t surface_width;
    // A row scales from a region source_trim pixels narrower than the
    // doubled row and, when source_height is 0, source_trim pixels lower.
    int32_t source_trim;
    int32_t source_height;
    // The color gradient spans the whole surface width, not the doubled row.
    bool shade_surface_width;
} ENGINE_CONFIG_TEXT_LAYOUT;

// Holds "draw_layout": how anm draws.
typedef struct {
    // A world quad takes 256 units per texture width; without it, as many
    // units as its sprite has pixels.
    bool scale_3d_quads_by_texture_size;
} ENGINE_CONFIG_DRAW_LAYOUT;

// Holds "gui_layout": how the gui lays its text out.
typedef struct {
    bool nameplates_reversed; // the nameplates draw last line first
    int32_t spell_name_align; // a ENGINE_CONFIG_ALIGN
    // The banner names draw cropped to their bars, a texture width away
    // (gui/draw.h), and their widths take whole pixels, rounded down, plus
    // banner_name_width_extra, up to the texture width.
    bool banner_crop;
    int32_t banner_name_width_extra;
    bool center_stage_label;
    bool right_align_bonus_popup;
    bool center_spell_bonus_label;
} ENGINE_CONFIG_GUI_LAYOUT;

// Holds "scores_layout": how the scores lay their rows out.
typedef struct {
    int32_t shot_name_align; // a ENGINE_CONFIG_SHOT_NAME_ALIGN
    // A score entry draws as three strings: the name, a 10-digit score at
    // 0.9 width and the stage or clear label.
    bool entry_columns;
    // The distance from a spell card's number to its capture rate.
    int32_t capture_x;
} ENGINE_CONFIG_SCORES_LAYOUT;

// Holds "music_room_layout": how the music room lays comments out.
typedef struct {
    // A translated comment row draws whole on both sprites of its row, the
    // second one 247 pixels to the left.
    bool comment_overlap;
} ENGINE_CONFIG_MUSIC_ROOM_LAYOUT;

// Holds "ending_layout": how the ending shows its text.
typedef struct {
    // Each text line of an ending is one half, shown whole on the first
    // sprite of its row in one step, and text that is valid UTF-8 loads as
    // UTF-8. Otherwise the ending reads its lines in halves of 32 bytes.
    bool whole_lines;
} ENGINE_CONFIG_ENDING_LAYOUT;

// Holds the number of spell cards and stages whose text the engine
// config can replace.
#define ENGINE_CONFIG_SPELL_COUNT 64
#define ENGINE_CONFIG_STAGE_COUNT 7

typedef ENGINE_TEXT(
    STRING_COUNT, ENGINE_CONFIG_SPELL_COUNT,
    ENGINE_CONFIG_STAGE_COUNT) ENGINE_CONFIG_TEXT;

// Holds the engine config, one part per member of the JSON object.
typedef struct {
    ENGINE_CONFIG_TEXT_LAYOUT text_layout;
    ENGINE_CONFIG_DRAW_LAYOUT draw_layout;
    ENGINE_CONFIG_GUI_LAYOUT gui_layout;
    ENGINE_CONFIG_SCORES_LAYOUT scores_layout;
    ENGINE_CONFIG_MUSIC_ROOM_LAYOUT music_room_layout;
    ENGINE_CONFIG_ENDING_LAYOUT ending_layout;
    NOTE_CONFIG notes; // "notes"
    ENGINE_CONFIG_TEXT text;
} ENGINE_CONFIG;

extern const ENGINE_CONFIG *const g_EngineConfig;

// Returns the name of spell card card that the engine config gives, or
// original where it gives none or card is out of range.
const char *EngineConfig_GetSpellName(int32_t card, const char *original);

// Loads the engine config from the engine config file of files, as
// EngineFile_Load does, and puts its strings in g_Strings. Call first in
// init.
void EngineConfig_Load(VFS *files);

// Releases the engine config and puts the original's strings back in
// g_Strings. Call last in shutdown.
void EngineConfig_Free(void);
