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

// Uploads up to 100 tiles to both physical pages. Borrows stage/map data
// until End or DropStreams; decoded tiles may be freed after upload.
// Selects the stage's draw callback. Clears stage state on failure. Begin
// and End retain the mask color and carpet counters. Stage 5 Begin resets
// star positions; End retains them. Borrows stage_sprites until End;
// Stage 5 requires one 96x80 colors-only image.
RESULT Background_Begin(
    STAGE stage, const STAGE_SCRIPT *script, const STAGE_MAP *map,
    const TILE_IMAGES *tiles, const SPRITE_BANK *stage_sprites);
void Background_End(void);

// Clears retained stage-effect state once at fresh MAIN entry, before Begin.
void Background_ResetStageEffects(void);

// Copies the mask color, Yuuka background state/fade and first 12 shapes
// across the shot allocation boundary. Get before Player_Update and Set
// after every return, including Game Over. Retains the other shapes and
// background animation state. Applies throughout MAIN.
void Background_GetShotTail(SHOT_TAIL_VALUES *tail);
void Background_SetShotTail(const SHOT_TAIL_VALUES *tail);

// Draws Yuuka's final-stage backdrop, advancing its retained animation.
// Borrows masks and patterns for this call and ORs the palette-show fact.
// Reports unowned patterns, masks, checkerboard descriptors or clip calls
// at use, retaining earlier state and pixel changes. Requires only End
// after failure. Begin/End retain the animation; ResetStageEffects clears it.
// An unselected clip leaves motion unchanged. Mono drawing consumes the
// first 32 bytes of the bound raw packet, including larger sprite packets.
RESULT Background_DrawYuuka6(
    uint8_t boss_phase, int16_t boss_frame, const TRANSITION_MASKS *masks,
    const BFNT_PATTERN_IMAGE patterns[256], bool *palette_changed);

// Runs the selected stage effect after Gather and before Bomb drawing.
// Freezes stars during boss phases 1..253; scroll_active selects their origin.
// Retains current-page pixels while changing the ring and dirty flags.
// Reports missing table entries or tiles at use, retaining earlier writes.
// Requires only End after failure.
RESULT Background_DrawStage(
    uint16_t frame, uint8_t boss_phase, bool scroll_active);

// Marks the stage effect before restoring dirty tiles, including frozen stars.
void Background_InvalidateStage(void);

// Drops stopped stage/map borrows while retaining the ring and tile bank.
void Background_DropStreams(void);

void Background_SetSpeed(uint8_t speed);
void Background_SetDisplayLine(uint16_t line);

// Retains the complete byte; mask drawing uses its low four bits. Set zero
// once at fresh MAIN entry, before the first stage begins.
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

// Runs after actor drawing and waiting, before flipping pages. Prepares the
// current page's origin, advances STD/MAP and copies revealed physical rows.
// Preserves the initial speed chunk length and the previous-advance GDC gate.
// Splits a tail copy at only one tile boundary, retaining source-bank spill
// and destination writes into the hidden tail or plane aliases afterward.
void Background_Update(bool scroll_active);
