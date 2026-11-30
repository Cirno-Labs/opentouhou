#pragma once

// Owns battle text, the round banner and attack-warning presentation.
// Draw operations run once per actual battle draw, never presentation.

#include "th03/assets/fonts.h"
#include "th03/assets/sprites.h"
#include "th03/random.h"
#include "th03/session.h"

#include "pc98/zun/bfnt.h"

void Hud_Init(void);

// Writes the story life symbols from right to left without clearing old cells.
void Hud_DrawLives(const TEXT_GLYPH gaiji[256], uint8_t lives);

// Starts the banner and resets warning phases; number is the zero-based
// story stage or round. Keeps warning brightness and pulse direction.
void Hud_BeginRound(SESSION_MODE mode, uint8_t number);

// Reports whether formations must wait for the round banner.
bool Hud_IsIntroActive(void);
void Hud_UpdateIntro(RANDOM *random);

// Uses the 22 decoded 32x16 cells of ROUND.BF2. Preserves draw-owned
// banner changes; skipped battle draws must skip this call.
void Hud_DrawIntro(const BFNT *patterns);

// Writes both bottom-row attack levels using the current Gauge state.
void Hud_DrawLevels(const TEXT_GLYPH gaiji[256]);

// Draws each fresh warning portrait in its owner's field and acknowledges it.
void Hud_DrawWarnings(const SPRITE_BANK *const portraits[2]);

// Starts the pending 27-refresh flash, writes levels and warning text,
// and flushes sound 19 immediately. Returns true when a flash starts.
bool Hud_BeginWarningFlash(const TEXT_GLYPH gaiji[256]);

// Shows one flash palette without advancing simulation. Returns true while
// another flash refresh is required; the final refresh shows tone 100.
bool Hud_UpdateWarningFlash(void);

// Advances one owner's text fade and active Gauge pulse. palette is the
// immutable loaded enemy palette; completion activates the latest request.
void Hud_UpdateWarning(
    uint8_t player, const TEXT_GLYPH gaiji[256], const GFX_COLOR palette[16]);
