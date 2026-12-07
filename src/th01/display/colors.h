#pragma once

// th01's own palette: sixteen colors of signed four-bit components, their
// saved and resource copies, and fades that step the colors themselves.
// pc98/zun/palette of the later games keeps eight-bit colors under a tone
// instead, so th01 keeps this module under a name of its own.

#include "th01/display/video.h"

// Holds signed RGB components in the original's four-bit domain, in R, G, B
// order. Saved and resource colors normally hold 0 through 15.
typedef struct {
    int8_t colors[16][3];
} COLORS;

typedef struct {
    COLORS saved;
    COLORS resource;
    int32_t tone;
} COLORS_STATE;

typedef enum {
    COLORS_FADE_BLACK_IN,
    COLORS_FADE_BLACK_OUT,
    COLORS_FADE_WHITE_IN,
    COLORS_FADE_WHITE_OUT,
} COLORS_FADE_KIND;

// Holds one cooperative fade.
typedef struct {
    COLORS colors;
    COLORS_FADE_KIND kind;
    uint8_t remaining;
} COLORS_FADE;

// The one live palette, shared by every scene, and the colors that a boss
// hit flash or a fade restores in gameplay.
extern const COLORS_STATE *const g_Colors;
extern const COLORS *const g_StageColors;

// Sets the colors that a boss hit flash or a fade restores.
void Colors_SetStage(const COLORS *colors);

// Sets the stock saved palette, an empty resource palette and tone 100,
// leaving the DAC and the stage colors unchanged.
void Colors_Init(void);

// Quantizes eight-bit resource channels to their upper nibble. Ignores alpha.
void Colors_Import(COLORS *out, const GFX_COLOR colors[16]);

// Clamps signed components to 0 through 15, saves them and shows them.
// colors may alias g_Colors->saved or g_Colors->resource.
void Colors_SetColor(int32_t index, int32_t red, int32_t green, int32_t blue);
void Colors_Set(const COLORS *colors);
void Colors_SetGray(int32_t value);

// Saves colors as they are, without clamping or showing them.
void Colors_SetQuiet(const COLORS *colors);

// Sets the colors that the tone and Colors_ShowResource start from.
void Colors_SetResource(const COLORS *colors);
void Colors_ImportResource(const GFX_COLOR colors[16]);

// Shows a raw solid color without changing saved or resource colors. Masks
// components to four bits instead of clamping.
void Colors_ShowSolid(int32_t red, int32_t green, int32_t blue);

// Moves saved components one unit toward target, then clamps and shows them.
// With only_brighten, components above target stay unchanged.
void Colors_StepTo(const COLORS *target, bool only_brighten);

// Applies tone 0 (black) to 200 (white), 100 unchanged, to entries 1..15
// and shows all saved colors.
void Colors_SetTone(int16_t tone);

// Shows the resource palette directly, or applies its persistent ending tone.
void Colors_ShowResource(bool use_tone);

// Starts a sixteen-step black or white fade without changing the DAC.
// OUT fades from the saved colors at the start; IN toward the live ones.
void Colors_BeginFade(COLORS_FADE *fade, COLORS_FADE_KIND kind);

// Applies and shows one step of fade, and returns false once all steps are
// done.
bool Colors_FadeStep(COLORS_FADE *fade);
