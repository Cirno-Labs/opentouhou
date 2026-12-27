#pragma once

// Queues strings and draws them with ascii.anm's glyphs: the main queue at
// draw priority 28, the late queue at 21 and the frame rate counter
// at the top of the screen at 23. The calc at 1 empties both queues and
// counts the frames. Also loads capture.anm for the menus.

#include "th095/anm.h"

#include "core/base/result.h"
#include "core/base/utils.h"
#include "core/math/vec.h"

#include <stdint.h>

#define ASCII_SLOT 1
#define ASCII_CAPTURE_SLOT 3
#define ASCII_STRING_COUNT 256
#define ASCII_LATE_STRING_COUNT 64
#define ASCII_STRING_SIZE 64

typedef struct {
    char text[ASCII_STRING_SIZE];
    VEC3 pos;
    uint32_t color; // 0xAARRGGBB
    float scale_x;
    float scale_y;
    bool in_play_area; // drawn through the play area's camera
} ASCII_STRING;

typedef struct {
    // Counts the calcs since boot; menus blink by it.
    uint32_t update_count;
    ASCII_STRING strings[ASCII_STRING_COUNT];
    int32_t string_count;
    ASCII_STRING late_strings[ASCII_LATE_STRING_COUNT];
    int32_t late_string_count;
    // What strings take as they are queued.
    uint32_t color;
    float scale_x;
    float scale_y;
    bool in_play_area;
    float frame_rate; // shown by the counter
    bool shows_frame_rate; // set by the first Ascii_SetFrameRate
    bool hides_late_strings; // set by Ascii_HideLateStrings
    ANM_VM glyph;
} ASCII_TEXT;

extern const ASCII_TEXT *const g_AsciiText;

// Loads ascii.anm and capture.anm, sets the glyph up and adds the
// elements.
RESULT Ascii_Register(void);

// Sets update_count to 0.
void Ascii_ResetUpdateCount(void);

void Ascii_SetColor(uint32_t color);
void Ascii_SetScale(float x, float y);
void Ascii_SetInPlayArea(bool in_play_area);

// Sets the rate that the frame rate counter shows from the next draw on;
// the counter shows nothing before the first.
void Ascii_SetFrameRate(float rate);

// Hides the late queue from the next draw on, or shows it again: the
// photo print hides it on the frame that the photo is captured.
void Ascii_HideLateStrings(bool hidden);

// Queues text at pos on the main queue, cut to ASCII_STRING_SIZE - 1
// characters; drops it when the queue is full.
void Ascii_AddString(VEC3 pos, const char *text);
PRINTF_FORMAT(2, 3)
void Ascii_AddFormat(VEC3 pos, const char *format, ...);

// Like Ascii_AddString, on the queue drawn at 21. Its glyphs round to
// pixels only while unscaled.
void Ascii_AddLateString(VEC3 pos, const char *text);
PRINTF_FORMAT(2, 3)
void Ascii_AddLateFormat(VEC3 pos, const char *format, ...);
