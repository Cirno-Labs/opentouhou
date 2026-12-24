#pragma once

#include "th01/assets/loaders/font_assets.h"
#include "th01/assets/loaders/sprite_assets.h"
#include "th01/display/draw.h"

#include "core/base/memory.h"

// Caches fullwidth numerals, separate ASCII stage, difficulty and timer
// glyphs, and every glyph of strings.txt, from font.
RESULT Hud_LoadFont(
    const TEXT_FONT *font, const ALLOCATOR *allocator, FONTS_TEXT *out);
RESULT Hud_ValidateAssets(
    const GRF *mask, const PTN *sprites, const FONTS_TEXT *font);

// Allocates the HUD's background snapshots in a caller-owned arena.
// Initialize once per main scene.
void Hud_Init(const ALLOCATOR *allocator);

// Selects the HUD mask, the stage sprites for the life and bomb icons and
// the font. The selection persists across Hud_Reset.
void Hud_Load(const GRF *mask, const PTN *sprites, const FONTS_TEXT *font);

// Forgets the previously drawn values and keeps the snapshot storage.
void Hud_Reset(void);
void Hud_PutMask(void);

// Lives come from the session; the player passes its bombs.
void Hud_SnapResources(int16_t bombs);
void Hud_LivesPut(int16_t previous);
void Hud_BombsPut(int16_t bombs, int16_t previous);

// Redraws the changed digits of score, high score and combo on both pages.
void Hud_ScoreAndCombo(uint32_t score, int16_t combo);

// Snapshots the stage label from the current page, draws it, then copies
// the 16-pixel row from page 0 to page 1 and finishes on drawing page 0.
void Hud_SnapStage(void);

// Draws difficulty and restores/redraws the stage label on page 1 then page 0.
void Hud_PutStage(void);

// Snapshots the number backgrounds on first_stage, else restores the combo;
// resets the displayed combo and copies the rows to page 1.
void Hud_SnapNumbers(bool first_stage, uint32_t score);

// Preserves the duplicate first-quarter snapshot at x=512 for both halves.
void Hud_SnapTimer(uint16_t time);
void Hud_PutTimer(uint16_t time);

// Restores the stage HUD and redraws all numeric values.
void Hud_Redraw(
    bool first_stage, int16_t bombs, uint16_t time, uint32_t score,
    int16_t combo);

// Draws a centered red text line of any length; a glyph that the HUD's
// cache lacks is left out.
void Hud_PutMessage(const char *text);

// Allocates the HP bar's background cells in a caller-owned arena.
// Keep them alive across boss phases.
void Hud_InitHp(const ALLOCATOR *allocator);

// Selects red, striped and white HP sections without changing snapshots.
void Hud_BeginHp(uint16_t first_redwhite, uint16_t first_white);

// Empties the bar and keeps the snapshot storage.
void Hud_ResetHp(void);

// Snapshots cell i at x=128+i*16, despite drawing point i at x=128+i*8.
// Snapshots use the currently selected page; drawing finishes on page 0.
void Hud_RerenderHp(int16_t total);

// Restores the two-point cell containing new_hp on both pages.
// Keeps the original's wrong-section redraw for odd thresholds.
void Hud_DecrementHp(int16_t new_hp);

// Snapshots and draws exactly current. Completes only at total-1==current,
// including when a changing total has already fallen below current.
bool Hud_IncrementHp(int16_t total, int16_t current);
