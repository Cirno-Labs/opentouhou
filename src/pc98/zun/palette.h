#pragma once

// The 16-color analog palette and the tone it shows at: palette files,
// the stock colors, and the fades that step the tone toward black or white.

#include "core/base/types.h"
#include "core/gfx/types.h"
#include "core/vfs.h"

// How Palette_Show writes the colors: as they are, or as one gray level
// per color, or its inverse, for the monochrome LCD of some machines.
typedef enum {
    PALETTE_ANALOG,
    PALETTE_MONOCHROME,
    PALETTE_MONOCHROME_INVERTED,
} PALETTE_OUTPUT;

typedef struct {
    uint8_t colors[16][3];
    int16_t tone;
    PALETTE_OUTPUT output;
} PALETTE_STATE;

extern const PALETTE_STATE *const g_Palette;

typedef enum {
    PALETTE_FADE_FROM_BLACK,
    PALETTE_FADE_TO_BLACK,
    PALETTE_FADE_FROM_WHITE,
    PALETTE_FADE_TO_WHITE,
} PALETTE_FADE_KIND;

typedef struct {
    int16_t speed;
    int16_t target;
    int16_t delta;
    uint16_t wait;
    bool shown;
    bool active;
} PALETTE_FADE;

// Sets one DAC color from 4-bit channels.
typedef void PALETTE_SET_DAC(
    uint8_t index, uint8_t red, uint8_t green, uint8_t blue);

// Binds the palette to set_dac, which showing writes through, and sets
// the stock colors, analog output and tone without showing them.
void Palette_Bind(PALETTE_SET_DAC *set_dac);

// Sets the stock colors, analog output and tone again without showing them.
void Palette_Reset(void);
void Palette_GetDefaultColors(uint8_t colors[16][3]);

// Imports all eight channel bits and ignores alpha.
void Palette_Import(const GFX_COLOR colors[16]);

// Loads a palette file of exactly 16 four-bit RGB triplets, expanded to
// eight bits. Leaves out unchanged on failure.
RESULT Palette_LoadFile(VFS *files, const char *path, GFX_COLOR out[16]);

// Shows the palette at tone clamped to 0..200.
void Palette_Show(void);
void Palette_SetTone(int16_t tone);

// Sets tone without showing it.
void Palette_SetToneQuiet(int16_t tone);

// Sets one color's channels without showing them.
void Palette_SetColor(uint8_t index, uint8_t red, uint8_t green, uint8_t blue);

// Sets the output without showing it. The monochrome levels keep the original's
// channel weights.
void Palette_SetOutput(PALETTE_OUTPUT output);

// Starts a fade, showing its first tone at the next edge.
void Palette_BeginFade(
    PALETTE_FADE *fade, PALETTE_FADE_KIND kind, int16_t speed);

// Steps the fade, 18 palettes six tones apart, speed edges each; returns
// true when done. Nonpositive speed finishes at once.
bool Palette_FadeVSync(PALETTE_FADE *fade);
