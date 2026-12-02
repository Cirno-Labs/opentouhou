#pragma once

#include "th07/anm.h"

#include <stdint.h>

#define PAUSE_SPRITE_COUNT 10
#define PAUSE_CONTINUE_SPRITE_COUNT 6

typedef struct {
    int32_t state;
    int32_t state_frames;
    ANM_VM sprites[PAUSE_SPRITE_COUNT];
    ANM_VM background;
} PAUSE_MENU;

typedef struct {
    int32_t state;
    int32_t state_frames;
    ANM_VM sprites[PAUSE_CONTINUE_SPRITE_COUNT];
    ANM_VM background;
} PAUSE_CONTINUE_MENU;

void Pause_Update(PAUSE_MENU *menu);
void Pause_UpdateContinueMenu(PAUSE_CONTINUE_MENU *menu);
void Pause_DrawPauseMenu(PAUSE_MENU *menu);
void Pause_DrawContinueMenu(PAUSE_CONTINUE_MENU *menu);
