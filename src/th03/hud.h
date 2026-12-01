#pragma once

// Draws battle text, the round banner and attack warnings. The draw
// functions advance animation, so each runs once per drawn battle frame,
// not once per shown frame.

#include "th03/assets/fonts.h"
#include "th03/assets/sprites.h"
#include "th03/random.h"
#include "th03/session.h"

#include "pc98/zun/bfnt.h"
#include "pc98/zun/pi.h"

void Hud_Init(void);

// Clears all text to reversed black and makes both fields transparent white.
void Hud_Wipe(void);

// Writes the current Player counters. Bombs clear exactly one trailing cell.
void Hud_DrawHearts(const TEXT_GLYPH gaiji[256], uint8_t player);
void Hud_DrawBombs(const TEXT_GLYPH gaiji[256], uint8_t player);

// Writes round-win symbols without clearing older cells.
void Hud_DrawWins(const TEXT_GLYPH gaiji[256], uint8_t player, uint8_t wins);

// Writes both players' counters and attack levels, then story lives.
void Hud_DrawStatic(
    const TEXT_GLYPH gaiji[256], const SESSION *session, const uint8_t wins[2]);

// Restores the ENEMY picture's gauge strips, Hyper highlights and both bars.
// Run once per actual battle draw before scores and warning portraits.
void Hud_DrawGauges(const PI_IMAGE *enemy, uint16_t result_frame);

// Writes the story life symbols from right to left without clearing old cells.
void Hud_DrawLives(const TEXT_GLYPH gaiji[256], uint8_t lives);

// Starts the banner and resets warning phases; number is the zero-based
// story stage or round. Keeps warning brightness and pulse direction.
void Hud_BeginRound(SESSION_MODE mode, uint8_t number);

// Reports whether formations must wait for the round banner.
bool Hud_IsIntroActive(void);
void Hud_UpdateIntro(RANDOM *random);

// Uses the 22 decoded 32x16 cells of ROUND.BF2. Keeps the banner
// changes made on drawn frames; skipped battle draws must skip this call.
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

// Draws the loss banner and the winner's bouncing banner from LOSE.BF2.
void Hud_DrawDefeat(const BFNT *patterns, uint8_t loser, uint16_t result_frame);

// Starts the cover that closes over sixteen drawn frames. Starting a round
// resets its frame and midpoint but keeps the uncover chosen at the
// previous midpoint.
void Hud_BeginCover(void);
void Hud_UpdateTransition(void);
bool Hud_IsCovered(void);
