#pragma once

#include "th05/assets/loaders/font_assets.h"
#include "th05/session.h"

// Draws MAIN's side panel in text RAM: scores, lives, bombs, point item
// counts, graze, the dream and power bars, the rank and the boss HP bar.

// Holds the text the panel shows for counts above five icons.
typedef struct {
    FONTS_TEXT high_count;
} HUD_ASSETS;

// Holds every value the complete panel shows.
typedef struct {
    CHARACTER character;
    uint8_t rank;
    uint8_t lives;
    uint8_t bombs;
    uint8_t stage_point_items;
    uint16_t extend_point_items;
    uint8_t dream;
    uint16_t graze;
    uint8_t power;
    uint8_t shot_level;
    uint8_t score[8];
    uint8_t high_score[8];
} HUD_VALUES;

// Resolves the compiled high-count label. Leaves out empty on failure.
RESULT Hud_Load(
    const TEXT_FONT *font, const ALLOCATOR *allocator, HUD_ASSETS *out);

// Starts MAIN's HUD state. Borrows assets until End.
void Hud_Begin(const HUD_ASSETS *assets);

// Stops the HUD and forgets the retained HP and dream values.
void Hud_End(void);

// Draws the complete HUD. Requires rank 0..4 and shot level 0..9.
// Clears the displayed HP bar without resetting its retained value.
// Returns the result of Hud_DrawDream.
bool Hud_Draw(const HUD_VALUES *values);

// Converts eight raw digits per row, high score first. Wraps gaiji IDs to
// bytes and stops each string at its first zero glyph.
void Hud_DrawScores(const uint8_t score[8], const uint8_t high_score[8]);

// Draws one icon per life after the current one, or the count past five.
void Hud_DrawLives(uint8_t lives);

// Draws one icon per bomb, or the count past five.
void Hud_DrawBombs(uint8_t bombs);

// Draws the point items towards the next extend in cyan and the stage's
// point items in white below them.
void Hud_DrawPointItems(uint8_t stage_count, uint16_t extend_count);

// Draws the dream bar, 16 units per cell. Returns true when the value
// reached 128 from below since the last dream draw. That event earns the
// DreamBonus Max popup and a bullet clear of at least 20 frames.
bool Hud_DrawDream(uint8_t dream);

// Draws the stage's graze count.
void Hud_DrawGraze(uint16_t count);

// Draws the power bar in the color of the shot level. Requires shot
// level 0..9.
void Hud_DrawPower(uint8_t power, uint8_t shot_level);

// Raises the displayed HP by one or drops it immediately to the target.
// Retains the displayed value across stage changes until End.
void Hud_UpdateHp(int16_t current, int16_t maximum);
