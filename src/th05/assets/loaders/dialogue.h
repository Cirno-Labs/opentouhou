#pragma once

#include "th05/assets/loaders/font_assets.h"
#include "th05/assets/loaders/scripts.h"
#include "th05/assets/loaders/sprite_assets.h"
#include "th05/session.h"

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"

// Loads MAIN's in-stage dialogue: each character's part of _DM00.TX2 to
// _DM06.TX2, one file per stage, with its text glyphs and the pattern
// banks it loads, and the face sheets, KAO<character>.CD2 for the player
// and BSS<stage>.CD2 for the boss.

// A pattern bank that a script loads, by its file name.
typedef struct DIALOGUE_BANK {
    char name[13];
    BFNT_PATTERN_BANK bank;
    struct DIALOGUE_BANK *next;
} DIALOGUE_BANK;

// One command with its text glyph or its pattern bank resolved.
typedef struct {
    SCRIPT_COMMAND command;
    TEXT_GLYPH glyph;
    const DIALOGUE_BANK *bank;
} DIALOGUE_COMMAND;

// One character's script of one stage.
typedef struct {
    const DIALOGUE_COMMAND *commands;
    int32_t count;
} DIALOGUE_SCRIPT;

typedef struct {
    DIALOGUE_SCRIPT scripts[CHARACTER_COUNT][STAGE_EXTRA + 1];
    SPRITE_BANK player_faces[CHARACTER_COUNT];
    SPRITE_BANK boss_faces[STAGE_EXTRA + 1];
    DIALOGUE_BANK *banks;
} DIALOGUE_ASSETS;

// Preloads every script, glyph, bank and face sheet. Requires 128 by 128
// faces with alpha. The allocator keeps all storage, including partial
// loads.
RESULT DialogueAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    DIALOGUE_ASSETS *out);
