#pragma once

#include "th04/display/video.h"
#include "th04/wait.h"

typedef enum {
    PALETTE_ANALOG,
    PALETTE_LCD_POSITIVE,
    PALETTE_LCD_NEGATIVE,
} PALETTE_OUTPUT;

typedef struct {
    uint8_t colors[16][3];
    int16_t tone;
    PALETTE_OUTPUT output;
} PALETTE_STATE;

extern const PALETTE_STATE *const g_Palette;

typedef enum {
    PALETTE_BLACK_IN,
    PALETTE_BLACK_OUT,
    PALETTE_WHITE_IN,
    PALETTE_WHITE_OUT,
} PALETTE_FADE_KIND;

typedef struct {
    int16_t speed;
    int16_t target;
    int16_t delta;
    int16_t tone;
    uint16_t remaining;
    WAIT wait;
    bool shown;
    bool active;
} PALETTE_FADE;

// Sets the stock RGB8 colors, analog output and tone without showing them.
void Palette_Init(void);
void Palette_GetDefaultColors(uint8_t colors[16][3]);

// Imports raw RGB8 channels without showing them. Ignores alpha.
void Palette_Import(const GFX_COLOR colors[16]);

// Shows the palette with a locally clamped tone; preserves raw colors and tone.
void Palette_Show(void);
void Palette_SetTone(int16_t tone);

// Changes stored tone, one raw color or the resolved display mode without
// changing the shown DAC. LCD mode preserves the original channel weighting.
void Palette_SetToneQuiet(int16_t tone);
void Palette_SetColor(uint8_t index, uint8_t red, uint8_t green, uint8_t blue);
void Palette_SetOutput(PALETTE_OUTPUT output);

// Starts a fade with an initial IRQ-counter or GDC-edge wait.
void Palette_BeginFade(
    PALETTE_FADE *fade, const WAIT_CLOCK *clock, PALETTE_FADE_KIND kind,
    int16_t speed);

// Resumes admitted waits and shows 18 palettes, six tones apart. Keeps a
// local tone independent of other palette writes. Nonpositive speed finishes
// after the initial alignment wait. Returns true when finished.
bool Palette_UpdateFade(PALETTE_FADE *fade, const WAIT_CLOCK *clock);
