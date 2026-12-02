#pragma once

#include "th06/anm.h"

#include <stdint.h>

#define PAUSE_SPRITE_COUNT 6

typedef struct {
    int32_t state;
    int32_t state_frames;
    ANM_VM sprites[PAUSE_SPRITE_COUNT];
    ANM_VM background;
} PAUSE_MENU;

void Pause_Update(PAUSE_MENU *menu);
void Pause_UpdateContinueMenu(PAUSE_MENU *menu);
void Pause_DrawPauseMenu(PAUSE_MENU *menu);
void Pause_DrawContinueMenu(PAUSE_MENU *menu);
