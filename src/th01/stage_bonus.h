#pragma once

#include "th01/assets/loaders/font_assets.h"
#include "th01/display/colors.h"
#include "th01/display/draw.h"
#include "th01/hud.h"
#include "th01/input.h"
#include "th01/stage_timer.h"
#include "th01/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    uint8_t box[4];
} STAGE_BONUS_ASSETS;

typedef struct {
    PI_IMAGE background;
    PTN numerals;
    COLORS palette;
} STAGE_BONUS_TOTAL_ASSETS;

// Clears stage and total bonus state for a new gameplay session.
void StageBonus_Init(void);

// Loads the stage box mask of bonusbox.bmp into caller storage; out is null on
// error.
RESULT StageBonus_LoadAssets(
    VFS *files, const ALLOCATOR *allocator, STAGE_BONUS_ASSETS **out);

// Caches stage labels and fullwidth numerals from font.
RESULT StageBonus_LoadFont(
    const TEXT_FONT *font, const ALLOCATOR *allocator, FONTS_TEXT *out);
RESULT StageBonus_ValidateAssets(
    const STAGE_BONUS_ASSETS *assets, const FONTS_TEXT *font);

// Starts the bonus for a non-boss stage 1..20; keep its bindings until done.
bool StageBonus_Begin(
    const STAGE_BONUS_ASSETS *stage, const FONTS_TEXT *font,
    int16_t stage_number, const INPUT_SAMPLE *raw);

// Resumes the bonus; true when the player confirms, on key release.
bool StageBonus_Resume(
    const STAGE_BONUS_ASSETS *stage, const FONTS_TEXT *font,
    const INPUT_SAMPLE *raw);

// Loads CLEAR3.GRP and NUMB.PTN into the caller's grouped allocator.
RESULT StageBonus_LoadTotalAssets(
    VFS *files, const ALLOCATOR *allocator, STAGE_BONUS_TOTAL_ASSETS *out);

void StageBonus_InitTotal(void);

// Starts the boss-stage total for stage 5, 10, 15 or 20.
// Unlike the stage bonus, does not update the HUD or the extend threshold.
bool StageBonus_BeginTotal(
    const STAGE_BONUS_TOTAL_ASSETS *assets, int16_t stage_number,
    const INPUT_SAMPLE *raw, uint64_t host_tick);

// Resumes the total and returns true on confirmation. Advance only VSync and
// audio until then.
bool StageBonus_ResumeTotal(
    const STAGE_BONUS_TOTAL_ASSETS *assets, const INPUT_SAMPLE *raw,
    uint64_t host_tick);
