#pragma once

// The stage files STAGE?.DAT: the card and obstacle layout of each of the
// five stages of a stage group.

#include "core/io/reader.h"
#include "core/vfs.h"

#define STAGE_DATA_STAGE_COUNT 5
#define STAGE_DATA_ROWS 10
#define STAGE_DATA_COLUMNS 20

typedef enum {
    STAGE_DATA_OBSTACLE_NONE = 0,
    STAGE_DATA_BUMPER = 1,
    STAGE_DATA_TURRET_SLOW_1_AIMED = 2,
    STAGE_DATA_TURRET_SLOW_1_RANDOM_NARROW_AIMED = 3,
    STAGE_DATA_TURRET_SLOW_2_SPREAD_WIDE_AIMED = 4,
    STAGE_DATA_TURRET_SLOW_3_SPREAD_WIDE_AIMED = 5,
    STAGE_DATA_TURRET_SLOW_4_SPREAD_WIDE_AIMED = 6,
    STAGE_DATA_TURRET_SLOW_5_SPREAD_WIDE_AIMED = 7,
    STAGE_DATA_TURRET_QUICK_1_AIMED = 8,
    STAGE_DATA_TURRET_QUICK_1_RANDOM_NARROW_AIMED = 9,
    STAGE_DATA_TURRET_QUICK_2_SPREAD_WIDE_AIMED = 10,
    STAGE_DATA_TURRET_QUICK_3_SPREAD_WIDE_AIMED = 11,
    STAGE_DATA_TURRET_QUICK_4_SPREAD_WIDE_AIMED = 12,
    STAGE_DATA_TURRET_QUICK_5_SPREAD_WIDE_AIMED = 13,
    STAGE_DATA_PORTAL = 17,
    STAGE_DATA_BAR_TOP = 18,
    STAGE_DATA_BAR_BOTTOM = 19,
    STAGE_DATA_BAR_LEFT = 20,
    STAGE_DATA_BAR_RIGHT = 21,
} STAGE_DATA_OBSTACLE;

typedef struct {
    bool card;
    uint8_t card_extra_hp;
    STAGE_DATA_OBSTACLE obstacle;
} STAGE_DATA_CELL;

typedef struct {
    STAGE_DATA_CELL cells[STAGE_DATA_ROWS][STAGE_DATA_COLUMNS];
} STAGE_DATA_STAGE;

typedef struct {
    const STAGE_DATA_STAGE *stages;
} STAGE_DATA;

#define STAGE_GROUP_COUNT 7

// The layouts of one STAGE?.DAT and the names of its background and music.
typedef struct {
    STAGE_DATA layouts;
    uint8_t id;
    char background[8];
    char music[8];
} STAGE_GROUP;

// Loads all five STAGE?.DAT layouts in one allocation, ignoring the header;
// leaves out empty on failure. Keeps reader open.
RESULT StageAssets_Load(
    READER *reader, const ALLOCATOR *allocator, STAGE_DATA *out);

// Loads the five layouts of group 0..6 into the caller's grouped allocator;
// LoadGroupReader keeps its reader open, LoadGroup opens and closes
// STAGE{id}.DAT. Keep the group and its allocator alive while selected or
// cached.
RESULT StageAssets_LoadGroupReader(
    READER *reader, uint8_t id, const ALLOCATOR *allocator, STAGE_GROUP *out);
RESULT StageAssets_LoadGroup(
    VFS *files, uint8_t id, const ALLOCATOR *allocator, STAGE_GROUP *out);
