#pragma once

#include "th04/assets/loaders/sprite_assets.h"
#include "th04/session.h"

#include "pc98/zun/math16.h"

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

typedef struct {
    uint8_t stage_points;
    uint16_t dream_score;
    uint16_t spawned;
    uint16_t collected;
    uint16_t point_items;
    uint16_t max_point_items;
} ITEM_POOL;

extern const ITEM_POOL *const g_ItemPool;

// Starts fresh MAIN state. Borrows Session and a 16 by 16 pattern bank
// covering global patterns 44..50 until End. Performs no stage reset.
void ItemPool_Begin(const PATTERN_BANK *small_patterns);
void ItemPool_End(void);

// Clears the 32 active slots, retaining unused backing and splash state.
void ItemPool_ResetPool(void);

// Clears stage point items and dream count, retaining dream score.
void ItemPool_ResetStageCounters(void);

// Consumes one direct process random value, clears eight splash slots and
// their cursor, disables pulling and clears dream score. Retains counters.
void ItemPool_StartStage(void);

// Clears dream count for Continue without changing the retained score.
void ItemPool_ResetDreamCount(void);

// Loses one dream item, recomputes its score and draws the dream HUD.
void ItemPool_LoseDream(void);
void ItemPool_SetPull(bool active);

// Requests the next automatic drop or adds a concrete item 0..6. Advances
// the automatic drop cycle even when the pool is full; retains previous
// position on allocation. Adds a splash only when an item is allocated.
void ItemPool_Add(MATH16_VECTOR position, ITEM_KIND kind);

// Adds up to five miss drops with the original discarded random draws.
// Requires the shared random ring to have been filled before the call.
void ItemPool_AddMiss(MATH16_VECTOR player);

// Updates items in slot order, applies collection calls synchronously, then
// ages splashes. Keeps removed slots occupied until the following update.
void ItemPool_Update(MATH16_VECTOR player, uint8_t miss_time);
void ItemPool_Invalidate(void);

// Draws splashes before item sprites. Requires alive items to have passed
// Update's playfield bounds before drawing. Uses the current scroll line.
void ItemPool_Draw(bool scroll_active);
