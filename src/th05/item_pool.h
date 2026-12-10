#pragma once

#include "th05/session.h"

#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"

// Runs MAIN's 40 items, the 8 splashes that mark where they appear, their
// collection and points, the dream gauge that point items fill and the
// extends that point items earn. Keeps the original's quirks: Invalidate
// covers only the first 32 slots, the stage's point item count wraps at
// 256, life and bomb items raise their counts without a cap, and the
// pickup test uses the Y position from before the clamp at the top.

// The dream gauge's maximum, at which point items are worth the rank's
// full-dream value.
#define ITEM_DREAM_MAX 128

typedef enum {
    ITEM_NEXT_DROP = -1,
    ITEM_POWER,
    ITEM_POINT,
    ITEM_DREAM,
    ITEM_BIG_POWER,
    ITEM_BOMB,
    ITEM_LIFE,
    ITEM_FULL_POWER,
} ITEM_KIND;

// The pool's counters. dream runs 1..128 in play; extend_points counts the
// point items towards the next extend and stage_points those of the stage.
typedef struct {
    uint8_t dream;
    uint8_t stage_points;
    uint16_t extend_points;
    uint16_t spawned;
    uint16_t collected;
    uint16_t point_items;
    uint16_t max_point_items;
} ITEM_POOL;

// The pool's state, valid between Begin and End.
extern const ITEM_POOL *const g_ItemPool;

// Starts fresh MAIN state with dream 1 for rank 0..4, 4 being Extra.
// Borrows Session and a 16 by 16 pattern bank whose first image is global
// pattern 20 and which covers the item patterns 36..42, until End.
void ItemPool_Begin(uint8_t rank, const BFNT_PATTERN_BANK *small_patterns);
void ItemPool_End(void);

// Clears the 40 slots, retaining splashes.
void ItemPool_ResetPool(void);

// Clears the stage's point item count.
void ItemPool_ResetStageCounters(void);

// Consumes one direct process random value for the drop cycle, clears the
// eight splashes and their cursor and stops pulling. Retains counters.
void ItemPool_StartStage(void);

// Sets dream 1 without drawing, as a continue does.
void ItemPool_ResetDream(void);

// Sets dream 0..128 and draws it. Reaching 128 from below shows the dream
// popup and starts a bullet clear of at least 20 frames.
void ItemPool_SetDream(uint8_t dream);

// While pulling, items fly to the player and Add turns power, point and
// dream items and automatic drops into power items.
void ItemPool_SetPull(bool active);

// Requests the next automatic drop or adds a concrete item 0..6. Only every
// second request drops an item; the 64-entry drop table repeats after 128
// requests, even when the pool is full. Adds a splash only when an item is
// allocated; the splash cursor advances even when its slot is busy.
void ItemPool_Add(MATH16_VECTOR position, ITEM_KIND kind);

// Adds a point item at every position of the bullet pool's point_drops, in
// order. Call it right after BulletPool_Update.
void ItemPool_AddPointDrops(void);

// Adds up to five miss drops with the original discarded random draws, all
// full power items on the last life. Requires the shared random ring to
// have been filled before the call.
void ItemPool_AddMiss(MATH16_VECTOR player);

// Updates items in slot order, applies collection and the penalty of items
// that leave the playfield synchronously, then ages splashes. Keeps removed
// slots occupied until the following update.
void ItemPool_Update(MATH16_VECTOR player, uint8_t miss_time);
void ItemPool_Invalidate(void);

// Draws splashes before item sprites. Requires alive items to have passed
// Update's playfield bounds before drawing. Uses the current scroll line.
void ItemPool_Draw(bool scroll_active);
