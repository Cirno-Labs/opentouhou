#pragma once

#include "th05/assets/loaders/font_assets.h"
#include "th05/assets/loaders/scripts.h"
#include "th05/assets/loaders/sprite_assets.h"
#include "th05/session.h"

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"

// Loads MAIN's in-stage dialogue: each character's part of _DM00.TX2 to
// _DM06.TX2, one file per stage, and of the Stage 4 survivors' _DM08.TX2
// for Mai and _DM09.TX2 for Yuki, with its text glyphs, and the face
// sheets, KAO<character>.CD2 for the player and BSS<stage>.CD2 for the
// boss. The banks that a script loads are its stage's boss files.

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

// Preloads every script, glyph and face sheet. Requires 128 by 128 faces
// with alpha, and bank loads of the script's own stage, STnn.BB1 to
// STnn.BB4. The allocator keeps all storage, including partial
// loads.
RESULT DialogueAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    DIALOGUE_ASSETS *out);
