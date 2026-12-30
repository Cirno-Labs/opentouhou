#pragma once

#include "th11/anm.h"

#include "core/base/result.h"
#include "core/base/utils.h"

#include <stdint.h>

// Draws queued strings with ascii.anm's four glyph fonts, including shadows
// and the frame-rate counter. Owns the queue's lifetimes and draw settings.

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
    VEC3 pos;
    uint32_t color; // 0xAARRGGBB
    float scale_x;
    float scale_y;
    bool in_play_area;
    ASCII_FONT font;
    bool shadow;
    bool overlay;
    int32_t remaining_frames;
    uint32_t presentation_generation;
} ASCII_STRING;

typedef struct {
    ANM_VM glyph;
    ASCII_STRING strings[ASCII_STRING_COUNT];
    int32_t string_count;
    uint32_t color;
    float scale_x;
    float scale_y;
    bool in_play_area;
    ASCII_FONT font;
    bool shadow;
    bool overlay;
    int32_t lifetime;
    int32_t glyph_advance;
    uint32_t update_count;
    bool registered;
    bool active;
    float frame_rate;
    bool hides_frame_rate;
} ASCII_TEXT;

extern const ASCII_TEXT *const g_AsciiText;

// Loads ascii.anm and registers calc4, overlay43, counter59 and draw66.
// Starts inactive except for the counter. Removal releases ANM slots2 and0.
RESULT Ascii_Register(void);

void Ascii_Remove(void);

void Ascii_Activate(void);

// Starts the loading sprite once, at pos in screen coordinates, on layer22.
void Ascii_StartLoadingSprite(int32_t script, VEC3 pos);

// Sends interrupt1 to the loading sprite and its children, then forgets it.
void Ascii_StopLoadingSprite(void);

void Ascii_SetColor(uint32_t color);
void Ascii_SetScale(float x, float y);
void Ascii_SetInPlayArea(bool in_play_area);
void Ascii_SetShadow(bool shadow);
void Ascii_SetFont(ASCII_FONT font);
void Ascii_SetOverlay(bool overlay);

// Retains the next string for frames additional active calculations.
// Zero removes it on the next calculation.
void Ascii_SetLifetime(int32_t frames);

void Ascii_SetFrameRate(float rate);

// Suppresses the counter during the ending.
void Ascii_HideFrameRate(bool hidden);

// Queues text with the current settings, truncating to255 bytes.
void Ascii_AddString(VEC3 pos, const char *text);
PRINTF_FORMAT(2, 3)
void Ascii_AddFormat(VEC3 pos, const char *format, ...);

// Forces the last queued string to the small font, even when the queue
// was full and no new string was added.
PRINTF_FORMAT(2, 3)
void Ascii_AddFormatSmall(VEC3 pos, const char *format, ...);
