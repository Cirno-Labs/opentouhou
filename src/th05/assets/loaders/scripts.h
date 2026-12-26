#pragma once

#include "core/io/reader.h"

typedef struct {
    const uint8_t *bytes;
    uint8_t size;
    uint16_t offset;
} ENEMY_SCRIPT;

typedef struct {
    uint8_t script;
    int16_t x;
    int16_t y;
    uint8_t item;
    uint8_t subtype;
    uint16_t offset;
} STAGE_SPAWN;

typedef struct {
    uint16_t frame;
    uint16_t offset;
    uint16_t first_spawn;
    uint8_t spawn_count;
} STAGE_WAVE;

// order holds map section ids doubled, as the original stores them.
typedef struct {
    const uint8_t *storage;
    size_t storage_size;
    const char *stage_title;
    const char *stage_song_title;
    const char *boss_song_title;
    const uint8_t *order;
    uint8_t order_count;
    const uint8_t *speeds;
    uint8_t speed_count;
    ENEMY_SCRIPT scripts[32];
    uint8_t script_count;
    const STAGE_WAVE *waves;
    uint16_t wave_count;
    const STAGE_SPAWN *spawns;
    uint16_t spawn_count;
    uint16_t terminator;
} STAGE_SCRIPT;

typedef struct {
    uint8_t tiles[5][24];
} MAP_SECTION;

typedef struct {
    const MAP_SECTION *sections;
    uint8_t count;
    uint8_t required_tile_count;
} STAGE_MAP;

typedef struct {
    const uint8_t *actions;
    const uint8_t *focus;
    uint16_t frame_count;
} DEMO_DATA;

typedef struct {
    const char *text;
    size_t size;
} SCRIPT_TEXT;

// The TX2 dialogue commands.
typedef enum {
    DIALOGUE_SIDE_PLAYER,
    DIALOGUE_SIDE_BOSS,
    DIALOGUE_FACE,
    DIALOGUE_LOAD_PATTERNS,
    DIALOGUE_CLEAR_PATTERNS,
    DIALOGUE_MUSIC,
    DIALOGUE_SPRITE,
    DIALOGUE_WHITE_OUT,
    DIALOGUE_WHITE_IN,
    DIALOGUE_LINE,
    DIALOGUE_GAIJI,
    DIALOGUE_BOX,
    DIALOGUE_WIPE,
    DIALOGUE_TEXT,
    DIALOGUE_KEY,
    DIALOGUE_STOP,
} DIALOGUE_COMMAND_KIND;

// One TX2 command. value is the face, the fade speed, the gaiji or the
// sprite's pattern; left and top place the sprite; name is the file that
// LOAD_PATTERNS and MUSIC name, "$" stopping the music; text is a box
// character's CP932 pair.
typedef struct {
    DIALOGUE_COMMAND_KIND kind;
    int16_t left;
    int16_t top;
    uint8_t value;
    uint8_t text[2];
    char name[13];
} SCRIPT_COMMAND;

// Loads the three STD titles as UTF-8, then the order, speeds, bytecode
// and scheduled spawns, checking their bounds. Leaves out empty on failure;
// the spans outlive the reader.
RESULT Scripts_LoadStage(
    READER *reader, const ALLOCATOR *allocator, STAGE_SCRIPT *out);

// Loads the MAP sections and decodes visible VRAM addresses into tile
// indices. Leaves out empty on failure.
RESULT Scripts_LoadMap(
    READER *reader, const ALLOCATOR *allocator, STAGE_MAP *out);

// Checks that every doubled STD order entry names a loaded MAP section.
RESULT Scripts_ValidateStage(const STAGE_SCRIPT *stage, const STAGE_MAP *map);

// Loads the two banks of a 5000-frame stage demo or a 20000-frame Extra
// demo: actions, then focus. Leaves out empty on failure.
RESULT Scripts_LoadDemo(
    READER *reader, const ALLOCATOR *allocator, DEMO_DATA *out);

// Converts at most 65535 CP932 bytes to NUL-terminated UTF-8.
RESULT Scripts_LoadText(
    READER *reader, const ALLOCATOR *allocator, SCRIPT_TEXT *out);

void Scripts_FreeText(SCRIPT_TEXT *text, const ALLOCATOR *allocator);

// Decodes one character's script of a TX2 file: a header of five offsets,
// one per character and the end, then the bytecode.
RESULT Scripts_LoadDialogue(
    const uint8_t *bytes, size_t size, uint8_t character,
    const ALLOCATOR *allocator, SCRIPT_COMMAND **commands, int32_t *count);
