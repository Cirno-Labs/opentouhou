#pragma once

#include "th04/assets/loaders/font_assets.h"
#include "th04/assets/loaders/sprite_assets.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/base/array.h"
#include "core/vfs.h"
#include "pc98/zun/bfnt.h"

typedef struct DIALOGUE_SCRIPT DIALOGUE_SCRIPT;

typedef struct DIALOGUE_DATA DIALOGUE_DATA;

#define DIALOGUE_NAME_BYTES 12

#define DIALOGUE_NAME_SIZE 37

typedef enum {
    DIALOGUE_SKIP,
    DIALOGUE_BOX,
    DIALOGUE_TEXT,
    DIALOGUE_LINE,
    DIALOGUE_TONE,
    DIALOGUE_BLACK_IN,
    DIALOGUE_BLACK_OUT,
    DIALOGUE_WHITE_IN,
    DIALOGUE_WHITE_OUT,
    DIALOGUE_GAIJI,
    DIALOGUE_SHAKE,
    DIALOGUE_KEY,
    DIALOGUE_FACE,
    DIALOGUE_SPRITE,
    DIALOGUE_MUSIC_LOAD,
    DIALOGUE_MUSIC_STOP,
    DIALOGUE_MUSIC_START,
    DIALOGUE_EFFECT,
    DIALOGUE_CLEAR_PATTERNS,
    DIALOGUE_LOAD_PATTERNS,
    DIALOGUE_FREE_IMAGES,
    DIALOGUE_STOP_WAIT,
    DIALOGUE_STOP,
} DIALOGUE_COMMAND_KIND;

typedef struct DIALOGUE_BANK {
    char name[DIALOGUE_NAME_SIZE];
    BFNT_PATTERN_BANK bank;
    struct DIALOGUE_BANK *next;
} DIALOGUE_BANK;

typedef struct {
    int16_t value;
    bool present;
} DIALOGUE_PARAMETER;

typedef struct {
    DIALOGUE_COMMAND_KIND kind;
    DIALOGUE_PARAMETER parameters[3];
    int16_t fallback;
    uint16_t offset;
    bool set_default;
    bool poll;
    FONTS_TEXT text;
    const DIALOGUE_BANK *bank;
    char name[DIALOGUE_NAME_SIZE];
} DIALOGUE_COMMAND;

typedef ARRAY(DIALOGUE_COMMAND) COMMAND_ARRAY;

struct DIALOGUE_SCRIPT {
    DIALOGUE_COMMAND *commands;
    int32_t count;
    int32_t capacity;
    CHARACTER character;
    STAGE stage;
};

struct DIALOGUE_DATA {
    DIALOGUE_SCRIPT scripts[CHARACTER_COUNT][8];
    SPRITE_BANK faces[12];
    DIALOGUE_BANK *banks;
};

typedef struct {
    const DIALOGUE_SCRIPT *stage[CHARACTER_COUNT][7];
    const DIALOGUE_SCRIPT *bad[CHARACTER_COUNT];
    const DIALOGUE_DATA *data;
} DIALOGUE_ASSETS;

// Preloads all normal, Extra and bad-ending dialogue commands, portraits,
// pattern banks and glyphs. Uses canonical CP932 encoding of bounded UTF-8
// scripts and retains two-byte text units and original input poll points.
// Resolves resource names from at most twelve CP932 bytes to UTF-8.
// A line of the overlay of a script (core/text/text_overlay), keyed
// "<box>.<line>" from 0, replaces that text run's glyphs, one per code
// point, at the run's first glyph; "\n" in it adds a line break. A run
// ends at "\n" or the box's stop; the commands inside it stay. A
// character that the font lacks shows as a blank fullwidth cell, with a
// warning (pc98/zun/glyphs).
// Requires 128 by 128 alpha/color portraits within six player, four normal
// boss or three Extra slots.
// The allocator keeps all storage, including partial loads.
RESULT DialogueAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    DIALOGUE_ASSETS *out);
