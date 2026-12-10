#pragma once

#include "th05/assets/loaders/scripts.h"
#include "th05/assets/loaders/sprite_assets.h"
#include "th05/session.h"

#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"

// Runs the stage backgrounds over a tile ring. Stage 2 replaces its tile
// map with a falling particle stream and a pulsing color 0; stage 6 never
// scrolls. Boss phase backgrounds belong to the bosses.
//
// Scrolls a ring of 25 rows of 24 tiles through VRAM. The tile images sit
// in the unused right edge of both pages; a dirty map of 16x8 half-tiles
// restores what sprites covered; STD scroll speeds walk MAP sections into
// the ring, one tile row at a time.

typedef struct {
    uint8_t ring[25][24];
    uint16_t prepared_line[2];
    uint16_t scroll_line;
    uint16_t display_line;
    uint16_t section_cursor;
    uint16_t speed_cursor;
    int16_t last_delta;
    uint8_t row_in_section;
    uint8_t fraction;
    uint8_t speed;
    uint8_t previous_advance;
    bool streams_dropped;
    uint8_t mask_color;
} BACKGROUND;

extern const BACKGROUND *const g_Background;

// Begins the tile ring over the stage's scroll streams, halving the doubled
// STD section ids. Borrows map and speeds until End or
// Background_DropStreams. Clears the stage effect's particles; retains the
// brightness flash, which only ResetStageEffects clears. Clears stage state
// on failure.
RESULT Background_Begin(
    STAGE stage, const STAGE_SCRIPT *script, const STAGE_MAP *map,
    const TILE_IMAGES *tiles);
void Background_End(void);

// Clears retained stage-effect state once at fresh MAIN entry, before Begin.
void Background_ResetStageEffects(void);

// Runs the selected stage effect after Gather and before Bomb drawing; does
// nothing from 32 frames into the boss entrance until the boss explodes.
// Stage 2 holds scrolling off until frame 304, then wipes the tile map,
// spawns particles and pulses color 0: it writes scroll_active, color 0 and
// the tone, and sets palette_changed when it does. Particles draw the first
// 32 bytes of patterns 172..175. Reports missing patterns or tiles at use.
RESULT Background_DrawStage(
    uint16_t frame, uint8_t boss_phase, int16_t boss_phase_frame,
    const BFNT_PATTERN_IMAGE patterns[256], bool *scroll_active,
    bool *palette_changed);

// Marks the stage effect's previous positions before restoring dirty tiles.
void Background_InvalidateStage(void);

// Runs the tile ring's update after actor drawing and waiting; stage 6
// clears scroll_active first.
void Background_Update(bool *scroll_active);

// Drops stopped streams while retaining the ring and tile bank.
void Background_DropStreams(void);

void Background_SetSpeed(uint8_t speed);
void Background_SetDisplayLine(uint16_t line);

// Retains the complete byte; mask drawing uses its low four bits.
void Background_SetMaskColor(uint8_t color);

// Replaces one ring entry. Rejects missing tiles or ring cells.
RESULT Background_SetCell(uint16_t row, uint16_t column, uint8_t image);

// Replaces a ring entry from playfield Q12.4 coordinates, rounding down to
// pixels before dividing X into tiles. Rejects missing tiles or ring cells.
RESULT Background_SetTile(MATH16_VECTOR position, uint8_t image);
RESULT Background_SetTileVram(MATH16_VECTOR position, uint16_t offset);

// Marks 16x8 physical half-tiles using the drawing page's prepared origin.
// Retains the extra first row marked when a box ends exactly at row 400.
// Discards writes outside the owned dirty map.
void Background_Invalidate(
    MATH16_VECTOR center, uint16_t width, uint16_t height);
void Background_InvalidateColumn(uint16_t column);
void Background_InvalidateAll(void);

// Restores flagged half-tiles and clears their flags, before actor drawing.
void Background_DrawInvalidated(void);

// Restores all 400 physical rows without clearing invalidation flags.
void Background_DrawAll(void);

// Marks zero-mask tiles using the 2x2 box; paints one-mask tiles separately.
// Uses the current ring origin for painting, independent of the GDC origin.
void Background_InvalidateMask(const TRANSITION_MASKS *masks, uint8_t cel);
void Background_DrawMask(const TRANSITION_MASKS *masks, uint8_t cel);
