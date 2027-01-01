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
typedef struct DIALOGUE_SCRIPT {
    const DIALOGUE_COMMAND *commands;
    int32_t count;
    // The script before a translation edited it, which attract demos play so
    // that their recorded inputs stay in sync. nullptr when untranslated.
    const struct DIALOGUE_SCRIPT *untranslated;
} DIALOGUE_SCRIPT;

typedef struct {
    DIALOGUE_SCRIPT scripts[CHARACTER_COUNT][STAGE_EXTRA + 1];
    DIALOGUE_SCRIPT survivors[CHARACTER_COUNT][2];
    SPRITE_BANK player_faces[CHARACTER_COUNT];
    SPRITE_BANK boss_faces[STAGE_EXTRA + 1];
} DIALOGUE_ASSETS;

// Preloads every script, glyph and face sheet: _DM00.TX2 to _DM06.TX2,
// one a stage, and _DM08.TX2 (Mai) and _DM09.TX2 (Yuki) of the Stage 4
// survivors. Requires 128 by 128 faces with alpha, and bank loads of the
// script's own stage, STnn.BB1 to STnn.BB4.
RESULT DialogueAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    DIALOGUE_ASSETS *out);
