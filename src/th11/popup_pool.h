#pragma once

#include "th11/frame_timer.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Shows the numbers that rise from collected items, drawn with the
// glyphs of ascii.anm. They fade as the player comes near.

#define POPUP_COUNT 13
#define POPUP_DIGITS 12

typedef struct {
    bool active;
    int32_t length;
    // Holds the decimal digits from the ones up; glyph 10 is the dash of a
    // negative value.
    uint8_t glyphs[POPUP_DIGITS];
    // Holds the color as 0xAARRGGBB; the draw replaces the alpha by the
    // distance to the player.
    uint32_t color;
    FRAME_TIMER timer;
    VEC3 pos; // in the play area
} POPUP;

typedef struct {
    POPUP popups[POPUP_COUNT];
    // Holds the slot that the next number takes. It wraps at ten, so the
    // last three slots stay unused.
    int32_t next;
} POPUP_POOL;

extern const POPUP_POOL *const g_PopupPool;

// Clears the pool and adds the update (priority 15) and draw (41)
// elements. Reads player_pos until PopupPool_Remove. Fails, adding
// nothing, when player_pos is null or ascii.anm is not loaded in
// ASCII_SLOT.
RESULT PopupPool_Register(const VEC3 *player_pos);

// Removes both elements and the numbers. Does nothing when not
// registered.
void PopupPool_Remove(void);

// Shows value at pos in the next slot, replacing what was there. A
// negative value shows a dash. The number rises half a pixel a frame for
// 60 frames.
void PopupPool_Show(int32_t value, VEC3 pos, uint32_t color);
