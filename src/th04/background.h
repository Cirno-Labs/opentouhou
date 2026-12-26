#pragma once

#include "th04/assets/loaders/scripts.h"
#include "th04/assets/loaders/sprite_assets.h"
#include "th04/session.h"

#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"

typedef struct {
    MATH16_VECTOR position;
    uint8_t angle;
    uint8_t speed;
} SHOT_TAIL_SHAPE;

// The background values that shot allocations past the active pool alias in
// the original; ShotPool_UpdateFire reads and writes them through this copy.
typedef struct {
    uint8_t mask_color;
    uint8_t background_state;
    uint8_t background_fade;
    SHOT_TAIL_SHAPE shapes[12];
} SHOT_TAIL_VALUES;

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

// Uploads up to 100 tiles to both physical pages and selects the stage's
// draw callback. Borrows the stage map data and stage_sprites until End.
// Stage 5 requires one 96x80 colors-only image. Clears the stage state on
// failure.
RESULT Background_Begin(
    STAGE stage, const STAGE_SCRIPT *script, const STAGE_MAP *map,
    const TILE_IMAGES *tiles, const SPRITE_BANK *stage_sprites);
void Background_End(void);

// Clears retained stage-effect state once at fresh MAIN entry, before Begin.
void Background_ResetStageEffects(void);

// Copies the mask color, Yuuka background state/fade and first 12 shapes
// across the shot allocation boundary. Get before Player_Update and Set
// after every return, including Game Over.
void Background_GetShotTail(SHOT_TAIL_VALUES *tail);
void Background_SetShotTail(const SHOT_TAIL_VALUES *tail);

// Draws Yuuka's final-stage backdrop and advances its animation, which
// ResetStageEffects clears. Borrows masks and patterns for this call and
// ORs the palette-show fact. Reports unowned patterns, masks or clip
// calls at use; after a failure, only End is allowed.
RESULT Background_DrawYuuka6(
    uint8_t boss_phase, int16_t boss_frame, const TRANSITION_MASKS *masks,
    const BFNT_PATTERN_IMAGE patterns[256], bool *palette_changed);

// Runs the selected stage effect after Gather and before Bomb drawing.
// scroll_active selects the origin of the stars, which freeze during boss
// phases 1..253. Reports missing table entries or tiles at use; after a
// failure, only End is allowed.
RESULT Background_DrawStage(
    uint16_t frame, uint8_t boss_phase, bool scroll_active);

// Marks the stage effect before restoring dirty tiles, including frozen stars.
void Background_InvalidateStage(void);

// Drops stopped stage/map borrows while retaining the ring and tile bank.
void Background_DropStreams(void);

void Background_SetSpeed(uint8_t speed);
void Background_SetDisplayLine(uint16_t line);

// Retains the complete byte; mask drawing uses its low four bits.
void Background_SetMaskColor(uint8_t color);

// Replaces a ring entry from playfield Q12.4 coordinates, rounding down to
// pixels before dividing X into tiles. Rejects missing tiles or ring cells.
RESULT Background_SetTile(MATH16_VECTOR position, uint8_t image);
RESULT Background_SetTileVram(MATH16_VECTOR position, uint16_t offset);

// Marks 16x8 physical half-tiles using the drawing page's prepared origin.
// Retains the extra first row marked when a box ends exactly at row 400.
// Discards writes outside the owned dirty map.
void Background_Invalidate(
    MATH16_VECTOR center, uint16_t width, uint16_t height);
void Background_InvalidateAll(void);

// Restores flagged half-tiles and clears their flags, before actor drawing.
void Background_DrawInvalidated(void);

// Restores all 400 physical rows without clearing invalidation flags.
void Background_DrawAll(void);

// Marks zero-mask tiles using the 2x2 box; paints one-mask tiles separately.
// Uses the current ring origin for painting, independent of the GDC origin.
void Background_InvalidateMask(const TRANSITION_MASKS *masks, uint8_t cel);
void Background_DrawMask(const TRANSITION_MASKS *masks, uint8_t cel);

// Runs after actor drawing and waiting, before flipping pages.
void Background_Update(bool scroll_active);
