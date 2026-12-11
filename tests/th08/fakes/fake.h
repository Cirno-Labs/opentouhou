#pragma once

// The state of the th08 module fakes (fakes/<module>.c). Each fake
// implements its module's whole header, records its calls here and reads
// its answers from here; a test clears the structs of the fakes it links
// before use.

#include "th08/player.h"
#include "th08/stage.h"

#include "core/base/result.h"

#include <stdint.h>

typedef struct {
    STAGE state; // what g_Stage shows
    uint32_t tint;
    RESULT (*on_register)(void);
    void (*on_remove)(void);
} FAKE_STAGE;

// What g_Player shows, and what Player_IsYoukai answers.
extern PLAYER fake_PlayerState;
extern FAKE_STAGE fake_Stage;
