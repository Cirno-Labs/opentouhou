#pragma once

// Owns the in-battle round banner and its particles. Update belongs before
// formations; Draw belongs to actual battle draws, never presentation.

#include "th03/assets/fonts.h"
#include "th03/random.h"
#include "th03/session.h"

#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"

typedef enum {
    HUD_INTRO_STOPPED,
    HUD_INTRO_RESET,
    HUD_INTRO_RUNNING,
} HUD_INTRO_STATE;

typedef enum {
    HUD_INTRO_SLIDE,
    HUD_INTRO_BANNER,
    HUD_INTRO_CREATE_STARS,
    HUD_INTRO_MOVE_STARS,
    HUD_INTRO_FINISH,
} HUD_INTRO_PHASE;

typedef struct {
    MATH16_VECTOR center;
    int16_t velocity;
    uint8_t angle;
    uint8_t active;
    uint8_t turn_early;
    uint8_t turn_late;
} HUD_PARTICLE;

typedef struct {
    HUD_PARTICLE particles[128];
    HUD_INTRO_STATE state;
    HUD_INTRO_PHASE phase;
    int16_t frame;
    int16_t left;
    uint8_t image;
} HUD_INTRO_VIEW;

void Hud_Init(void);

// Writes the story life symbols from right to left without clearing old cells.
void Hud_DrawLives(const TEXT_GLYPH gaiji[256], uint8_t lives);

// Starts a round banner; number is the zero-based story stage or round.
void Hud_BeginIntro(SESSION_MODE mode, uint8_t number);
HUD_INTRO_VIEW Hud_GetIntroView(void);
void Hud_UpdateIntro(RANDOM *random);

// Uses the 22 decoded 32x16 cells of ROUND.BF2. Preserves draw-owned
// banner changes; skipped battle draws must skip this call.
void Hud_DrawIntro(const BFNT *patterns);
