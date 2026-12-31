#pragma once

#include "th11/anm.h"

#include "core/base/result.h"
#include "core/base/utils.h"

#include <stdint.h>

// Draws queued strings with ascii.anm's four glyph fonts, and the frame
// rate counter. A string may stay queued for a number of calculations.

#define ASCII_SLOT 2
#define ASCII_STRING_COUNT 320
#define ASCII_STRING_SIZE 256

typedef enum : int32_t {
    ASCII_FONT_NORMAL,
    ASCII_FONT_SMALL,
    ASCII_FONT_NUMBER,
    ASCII_FONT_RATE,
} ASCII_FONT;

typedef struct {
    char text[ASCII_STRING_SIZE];
    VEC3 pos; // screen pixels
    uint32_t color; // 0xAARRGGBB
    float scale_x;
    float scale_y;
    // Draws the string through the play area's render stage.
    bool in_play_area;
    ASCII_FONT font;
    bool shadow;
    // Draws the string at draw priority 43 instead of 66.
    bool overlay;
    // Counts the calculations the string stays queued after the next one.
    int32_t remaining_frames;
    // Keys the string's glyphs for draw interpolation.
    uint32_t presentation_generation;
} ASCII_STRING;

typedef struct {
    // Draws every glyph of every font.
    ANM_VM glyph;
    ASCII_STRING strings[ASCII_STRING_COUNT];
    int32_t string_count;
    // Holds the settings that the next string takes.
    uint32_t color;
    float scale_x;
    float scale_y;
    bool in_play_area;
    ASCII_FONT font;
    bool shadow;
    bool overlay;
    int32_t lifetime;
    int32_t glyph_advance; // pixels at scale 1
    // Counts the calculations that aged the queue.
    uint32_t update_count;
    // Tells whether the chain elements are added.
    bool registered;
    // Tells whether the queue's elements run.
    bool active;
    // Holds the rate that the frame rate counter shows.
    float frame_rate;
    // Tells whether a rate is set, before which the counter shows nothing.
    bool shows_frame_rate;
    bool hides_frame_rate;
    // Holds the loading screen's sprite, or 0 while none runs.
    ANM_ID loading_sprite;
} ASCII_TEXT;

extern const ASCII_TEXT *const g_AsciiText;

// Loads ascii.anm and adds the elements: the calculation at priority 4,
// and draws at 43, 59 and 66. Only the frame rate counter's draw runs
// until Ascii_Activate.
RESULT Ascii_Register(void);

// Removes the elements and frees ANM slots 2 and 0.
void Ascii_Remove(void);

// Lets the elements run.
void Ascii_Activate(void);

// Starts script of ascii.anm at pos in screen pixels, on layer 22, as the
// loading screen's sprite, unless that one runs already.
void Ascii_StartLoadingSprite(int32_t script, VEC3 pos);

// Sends interrupt 1 to the loading screen's sprite and its children, then
// forgets its id.
void Ascii_StopLoadingSprite(void);

void Ascii_SetColor(uint32_t color);
void Ascii_SetScale(float x, float y);
void Ascii_SetInPlayArea(bool in_play_area);
void Ascii_SetShadow(bool shadow);
void Ascii_SetFont(ASCII_FONT font);
void Ascii_SetOverlay(bool overlay);

// Keeps the next strings queued for frames calculations after the next
// one. Zero removes them at the next calculation.
void Ascii_SetLifetime(int32_t frames);

// Sets the rate that the frame rate counter shows from the next draw on.
void Ascii_SetFrameRate(float rate);

// Hides the frame rate counter from the next draw on, or shows it again.
// The ending hides it.
void Ascii_HideFrameRate(bool hidden);

// Queues text at pos with the current settings, cut to 255 bytes. A full
// queue drops it.
void Ascii_AddString(VEC3 pos, const char *text);

PRINTF_FORMAT(2, 3)
void Ascii_AddFormat(VEC3 pos, const char *format, ...);

// Does what Ascii_AddFormat does, in the small font. With the queue full,
// it sets the last queued string to the small font instead.
PRINTF_FORMAT(2, 3)
void Ascii_AddFormatSmall(VEC3 pos, const char *format, ...);
