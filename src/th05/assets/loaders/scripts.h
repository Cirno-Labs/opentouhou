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

// Loads the three STD titles as UTF-8, then bounded order, speeds, bytecode
// and scheduled spawns. Keeps original offsets relative to file byte 2,
// where the original's segment starts. Treats the wave marker as opaque.
// Scheduling and bytecode execution belong to the stage and enemy systems.
// Leaves out empty on failure; all spans survive closing reader.
RESULT Scripts_LoadStage(
    READER *reader, const ALLOCATOR *allocator, STAGE_SCRIPT *out);

// Loads MAP sections and decodes visible VRAM addresses into tile indices.
// Ignores the eight storage-only words in each row. Leaves out empty on
// failure.
RESULT Scripts_LoadMap(
    READER *reader, const ALLOCATOR *allocator, STAGE_MAP *out);

// Checks that every doubled STD order entry names a loaded MAP section.
RESULT Scripts_ValidateStage(const STAGE_SCRIPT *stage, const STAGE_MAP *map);

// Loads the two banks of a 5000-frame stage demo or a 20000-frame Extra
// demo: actions, then focus. Leaves out empty on failure.
RESULT Scripts_LoadDemo(
    READER *reader, const ALLOCATOR *allocator, DEMO_DATA *out);

// Converts at most 65535 CP932 bytes to NUL-terminated UTF-8. Rejects NUL
// bytes and invalid encoding; preserves commands and names as text.
// Command execution belongs to the cutscene and ending systems.
RESULT Scripts_LoadText(
    READER *reader, const ALLOCATOR *allocator, SCRIPT_TEXT *out);

void Scripts_FreeText(SCRIPT_TEXT *text, const ALLOCATOR *allocator);
