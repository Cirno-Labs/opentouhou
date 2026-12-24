#pragma once

#include "th05/assets/loaders/font_assets.h"
#include "th05/assets/loaders/scripts.h"
#include "th05/assets/loaders/sprite_assets.h"
#include "th05/session.h"

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"

// Loads MAIN's in-stage dialogue: each character's scripts of _DMnn.TX2 with
// their text glyphs, and the face sheets KAO<character>.CD2 of the player
// and BSS<stage>.CD2 of the boss.

// One command with its text glyph, or for a bank load the index of the
// stage's boss bank, 0 for STnn.BB1.
typedef struct {
    SCRIPT_COMMAND command;
    TEXT_GLYPH glyph;
    uint8_t bank;
} DIALOGUE_COMMAND;

// One character's script of one stage.
typedef struct {
    const DIALOGUE_COMMAND *commands;
    int32_t count;
} DIALOGUE_SCRIPT;

typedef struct {
    DIALOGUE_SCRIPT scripts[CHARACTER_COUNT][STAGE_EXTRA + 1];
    DIALOGUE_SCRIPT survivors[CHARACTER_COUNT][2];
    SPRITE_BANK player_faces[CHARACTER_COUNT];
    SPRITE_BANK boss_faces[STAGE_EXTRA + 1];
} DIALOGUE_ASSETS;

// Preloads every script, glyph and face sheet: _DM00.TX2 to _DM06.TX2, one a
// stage, and _DM08.TX2 (Mai) and _DM09.TX2 (Yuki) of the Stage 4 survivors.
// Requires 128 by 128 faces with alpha, and bank loads of the script's own
// stage, STnn.BB1 to STnn.BB4. A line of the overlay of a script file
// (core/text/text_overlay), keyed "<character>.<box>.<line>" from 0, replaces
// that text run's glyphs, one per code point, at the run's first glyph; "\n" in
// it adds a line break. A run ends at a line break, a wipe or the box's key
// wait; the commands inside it stay. A character that the font lacks shows as a
// blank fullwidth cell, with a warning (pc98/zun/glyphs). The allocator keeps
// all storage, including partial loads.
RESULT DialogueAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    DIALOGUE_ASSETS *out);
