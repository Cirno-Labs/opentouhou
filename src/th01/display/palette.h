#pragma once

#include "th01/display/video.h"

// Holds signed RGB components in the original's four-bit domain, in R, G, B
// order. Saved and resource colors normally hold 0 through 15.
typedef struct {
    int8_t colors[16][3];
} PALETTE;

typedef struct {
    PALETTE saved;
    PALETTE resource;
    int32_t tone;
} PALETTE_STATE;

typedef enum {
    PALETTE_FADE_BLACK_IN,
    PALETTE_FADE_BLACK_OUT,
    PALETTE_FADE_WHITE_IN,
    PALETTE_FADE_WHITE_OUT,
} PALETTE_FADE_KIND;

// Holds one cooperative fade.
typedef struct {
    PALETTE colors;
    PALETTE_FADE_KIND kind;
    uint8_t remaining;
} PALETTE_FADE;

// The one live palette, shared by every scene, and the colors that a boss
// hit flash or a fade restores in gameplay.
extern const PALETTE_STATE *const g_Palette;
extern const PALETTE *const g_StagePalette;

// Sets the colors that a boss hit flash or a fade restores.
void Palette_SetStage(const PALETTE *colors);

// Sets the stock saved palette, an empty resource palette and tone 100,
// leaving the DAC and the stage colors unchanged.
void Palette_Init(void);

// Quantizes eight-bit resource channels to their upper nibble. Ignores alpha.
void Palette_Import(PALETTE *out, const GFX_COLOR colors[16]);

// Clamps signed components to 0 through 15, saves them and shows them.
// colors may alias g_Palette->saved or g_Palette->resource.
void Palette_SetColor(int32_t index, int32_t red, int32_t green, int32_t blue);
void Palette_Set(const PALETTE *colors);
void Palette_SetGray(int32_t value);

// Saves colors as they are, without clamping or showing them.
void Palette_SetQuiet(const PALETTE *colors);

// Sets the colors that the tone and Palette_ShowResource start from.
void Palette_SetResource(const PALETTE *colors);
void Palette_ImportResource(const GFX_COLOR colors[16]);

// Shows a raw solid color without changing saved or resource colors. Masks
// components to four bits instead of clamping.
void Palette_ShowSolid(int32_t red, int32_t green, int32_t blue);

// Moves saved components one unit toward target, then clamps and shows them.
// With only_brighten, components above target stay unchanged.
void Palette_StepTo(const PALETTE *target, bool only_brighten);

// Applies tone 0 (black) to 200 (white), 100 unchanged, to entries 1..15
// and shows all saved colors.
void Palette_SetTone(int32_t tone);

// Shows the resource palette directly, or applies its persistent ending tone.
void Palette_ShowResource(bool use_tone);

// Starts a sixteen-step black or white fade without changing the DAC.
// OUT fades from the saved colors at the start; IN toward the live ones.
void Palette_BeginFade(PALETTE_FADE *fade, PALETTE_FADE_KIND kind);

// Applies and shows one step of fade, and returns false once all steps are
// done.
bool Palette_FadeStep(PALETTE_FADE *fade);
