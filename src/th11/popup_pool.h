#pragma once

#include "th11/frame_timer.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Owns the rising score numbers and their shared ascii.anm glyph VM.
// Runs their lifetime and distance fade on the calculation and draw chains.

#define POPUP_COUNT 13
#define POPUP_DIGITS 12

typedef struct {
    bool active;
    int32_t length;
    // Stores decimal digits from the ones up; glyph 10 is a negative value.
    uint8_t glyphs[POPUP_DIGITS];
    uint32_t color; // 0xAARRGGBB; drawing replaces alpha by player distance
    FRAME_TIMER timer;
    VEC3 pos; // in the play area
} POPUP;

typedef struct {
    POPUP popups[POPUP_COUNT];
    // Wraps at ten; the last three slots are never allocated.
    int32_t next;
} POPUP_POOL;

extern const POPUP_POOL *const g_PopupPool;

// Clears the pool and registers calculation 15 and drawing 41. Borrows
// player_pos and the loaded ASCII_SLOT file until Remove. Missing either
// fails with no callbacks or resources retained. Replaces a prior registration.
RESULT PopupPool_Register(const VEC3 *player_pos);

// Removes both callbacks and the glyph VM, keeping the borrowed ANM file.
// Accepts an unregistered pool and repeated calls.
void PopupPool_Remove(void);

// Replaces the next slot with value, which rises at half a pixel per frame
// until its timer exceeds 60. Starts the timer at -1. Requires registration.
void PopupPool_Show(int32_t value, VEC3 pos, uint32_t color);
