#pragma once

#include "th04/assets/loaders/fonts.h"
#include "th04/session.h"

typedef struct {
    FONTS_TEXT high_count;
} HUD_ASSETS;

typedef struct {
    CHARACTER character;
    uint8_t rank;
    uint8_t lives;
    uint8_t bombs;
    uint8_t point_items;
    uint16_t dream;
    uint16_t graze;
    uint8_t power;
    uint8_t shot_level;
    uint8_t score[8];
    uint8_t high_score[8];
} HUD_VALUES;

// Resolves the compiled high-count label. Leaves out empty on failure.
RESULT Hud_Load(
    const TEXT_FONT *font, const ALLOCATOR *allocator, HUD_ASSETS *out);
void Hud_Free(HUD_ASSETS *assets, const ALLOCATOR *allocator);

// Starts MAIN's HUD state. Borrows assets until End, before Free.
void Hud_Begin(const HUD_ASSETS *assets);
void Hud_End(void);

// Draws the complete HUD. Requires rank 0..4 and shot level 0..9.
// Clears the displayed HP bar without resetting its retained value.
void Hud_Draw(const HUD_VALUES *values);

// Converts eight raw digits per row, high score first. Wraps gaiji IDs to
// bytes and stops each string at its first zero glyph.
void Hud_DrawScores(const uint8_t score[8], const uint8_t high_score[8]);
void Hud_DrawLives(uint8_t lives);
void Hud_DrawBombs(uint8_t bombs);
void Hud_DrawPointItems(uint8_t count);
void Hud_DrawDream(uint16_t score);
void Hud_DrawGraze(uint16_t count);

// Requires shot level 0..9.
void Hud_DrawPower(uint8_t power, uint8_t shot_level);

// Raises the displayed HP by one or drops it immediately to the target.
// Retains the displayed value across stage changes until End.
void Hud_UpdateHp(int16_t current, int16_t maximum);
