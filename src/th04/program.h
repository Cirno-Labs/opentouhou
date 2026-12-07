#pragma once

// Owns application assets and resident sound/VSync service around the scenes.

#include "th04/gameplay.h"
#include "th04/scene.h"

#include "core/base/arena.h"
#include "core/host/sdl.h"
#include "pc98/zun/random.h"

// Raised on each physical edge before the logical VSync counters advance;
// data is nullptr.
#define PROGRAM_EVENT_VSYNC "program/vsync"

typedef struct {
    bool initialized;
    SESSION session;
    INPUT_FRAME input;
    uint16_t count1;
    uint16_t count2;
    RANDOM_STATE random;
    GAMEPLAY_VIEW gameplay;
} PROGRAM_VIEW;

extern const GAME_DESC g_GameDesc;

// Copies resident session, clocks, input, RNG and current gameplay state.
void Program_GetView(PROGRAM_VIEW *out);
