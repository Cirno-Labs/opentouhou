#pragma once

// The playfield that gameplay draws on: the slot states and positions of
// its entities, and the two pages and the scroll line of the current frame.

#include "core/base/types.h"

// The slot state of a playfield entity.
typedef enum {
    ENTITY_FREE,
    ENTITY_ACTIVE,
    ENTITY_REMOVE,
} ENTITY_STATE;

typedef struct {
    int16_t x;
    int16_t y;
} ENTITY_POINT;

// The two pages and the scroll line that one gameplay frame draws with.
typedef struct {
    uint8_t back;
    uint8_t front;
    int16_t scroll;
} PLAYFIELD_PAGES;

// The current back and front pages and the scroll line, which everything
// drawn on the playfield reads.
extern const PLAYFIELD_PAGES *const g_PlayfieldPages;

// Zeroes the pages and the scroll line, for a new run or stage.
void Playfield_Clear(void);

// Sets front to page 1 and back to page 0.
void Playfield_ResetPages(void);

// Sets the scroll line, which the background's page scroll moves.
void Playfield_SetScroll(int16_t scroll);

// Shows the back page and draws on the other one.
void Playfield_Flip(void);
