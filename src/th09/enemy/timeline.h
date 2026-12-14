#pragma once

#include "th09/side.h"

#include "core/base/result.h"
#include "core/math/vec.h"
#include "stg/timer.h"

#include <stdint.h>

// Walks the timelines of enemy.ecl that spawn each side's enemies. Both
// sides play the file's timelines in one shuffled order, one after another.

// The most timelines a file may hold: the order keeps an index in 7 bits.
#define ENEMY_TIMELINE_COUNT 0x80
// The entries of the shared order; each round starts it again.
#define ENEMY_TIMELINE_ORDER_COUNT 0x100
#define ENEMY_SIGNAL_COUNT 4

// Selects what an entry of a timeline does on its frame. The spawns place
// the enemy at the entry's x, at a random x from x_min to x_max, or
// anywhere in the play area, mirrored while the timeline is. The _MIRRORED
// ones mirror the timeline from then on. A negative life or score gives
// the enemy those of its subroutine. 6, 7 and 9 do nothing in th09.
typedef enum {
    ENEMY_TIMELINE_SPAWN = 0,
    ENEMY_TIMELINE_SPAWN_ALSO = 1, // as SPAWN
    ENEMY_TIMELINE_SPAWN_RANDOM = 2,
    ENEMY_TIMELINE_SPAWN_ANYWHERE = 3,
    ENEMY_TIMELINE_SPAWN_RANDOM_MIRRORED = 4,
    ENEMY_TIMELINE_SPAWN_ANYWHERE_MIRRORED = 5,
    ENEMY_TIMELINE_INTERRUPT_BOSS = 8,
    ENEMY_TIMELINE_WAIT_BOSS = 10, // waits while boss arg is active
    // Spawns with no item and the point and power items of the entry.
    ENEMY_TIMELINE_SPAWN_ITEMS = 11,
    ENEMY_TIMELINE_SPAWN_ITEMS_MIRRORED = 12,
    // Waits until a timeline signals arg, and takes the signal.
    ENEMY_TIMELINE_WAIT_SIGNAL = 13,
    // Puts arg into every free one of the side's signals.
    ENEMY_TIMELINE_SIGNAL = 14,
    ENEMY_TIMELINE_SPAWN_AGAIN = 15, // as SPAWN
    ENEMY_TIMELINE_OPEN_CONTINUE = 16, // marks the continue menu as open
    // Spawns as SPAWN and marks the enemy as a lead (ENEMY_FLAGS.lead).
    ENEMY_TIMELINE_SPAWN_LEAD = 17,
} ENEMY_TIMELINE_OP;

// Holds one entry of a timeline. The last entry has a negative time.
typedef struct {
    int32_t time;
    int16_t opcode; // ENEMY_TIMELINE_OP
    uint8_t difficulty_mask;
    union {
        // The spawns: pos.x is x_min for the random spawns.
        struct {
            int32_t sub;
            VEC3 pos;
            float x_max;
            int32_t life;
            int32_t item;
            int32_t score;
            int32_t point_items;
            int32_t power_items;
        } spawn;
        // The others: arg, and the interrupt of
        // ENEMY_TIMELINE_INTERRUPT_BOSS.
        struct {
            int32_t arg;
            int32_t interrupt;
        } other;
    } args;
} ENEMY_TIMELINE_ENTRY;

// Holds a side's timelines and where it is in them.
typedef struct {
    ENEMY_TIMELINE_ENTRY *timelines[ENEMY_TIMELINE_COUNT];
    int32_t count;
    // The timeline running, or nullptr between two; and its next entry.
    const ENEMY_TIMELINE_ENTRY *entries;
    int32_t index;
    TIMER time;
    TIMER delay; // counts down before the first timeline of a round
    bool mirrored; // mirrors the spawns; the _MIRRORED spawns set it
    uint8_t order_index; // the next entry of the shared order
    // Hold the values that the side's timelines pass each other; -1 for
    // none.
    int32_t signals[ENEMY_SIGNAL_COUNT];
} ENEMY_TIMELINE;

// The timelines of SIDE_P1 and SIDE_P2.
extern const ENEMY_TIMELINE *const g_EnemyTimelines;

// Loads side's timelines from enemy.ecl. A file whose version is not
// 0x900, that has no timeline or more than ENEMY_TIMELINE_COUNT, whose
// header or timelines run past its end, or that spawns a subroutine past
// its last fails the load. SIDE_P1's load shuffles the order (as
// EnemyTimeline_Shuffle); then the side waits 200 frames before the first
// timeline of the order.
RESULT EnemyTimeline_Load(SIDE_ID side);

// Frees side's timelines.
void EnemyTimeline_Free(SIDE_ID side);

// Draws the shared order from the gameplay generator: per entry, a
// timeline of SIDE_P1's file and whether it runs mirrored.
void EnemyTimeline_Shuffle(void);

// Starts side's first timeline of the order again, 200 frames from now,
// as a round starts. SIDE_P1's shuffles the order first.
void EnemyTimeline_Reset(SIDE_ID side);

// Runs side's timeline, or between two starts the next of the order when
// may_start. The timeline waits while dialogue runs and while the delay
// counts down, then runs the entries due on this frame on the difficulty
// and skips the ones whose frame has passed. An entry that waits holds the
// frame count back, so it runs again on the next frame.
void EnemyTimeline_Update(SIDE_ID side, bool may_start);
