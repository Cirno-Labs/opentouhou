#pragma once

#include "th09/anm.h"
#include "th09/side.h"

#include "core/base/result.h"
#include "core/base/utils.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs the ASCII text queue and the score popups of both sides. Records
// atlas glyphs and popups into the supplied frame.

#define ASCII_STRING_COUNT 0x100
#define ASCII_POPUP_COUNT 100 // per side
#define ASCII_POPUP_DIGIT_COUNT 12
// Number the slot of capture.anm and its first sprite and script.
// text.anm's are numbered from 0x700; capture.anm's follow its 0x24
// sprites, more than its scripts (test_th09_data.c checks).
#define ASCII_CAPTURE_SLOT 3
#define ASCII_CAPTURE_SPRITE 0x724

typedef struct {
    char *text;
    VEC3 pos; // screen pixels
    uint32_t color;
    float scale_x;
    float scale_y;
} ASCII_STRING;

typedef struct {
    // Least significant first.
    uint8_t digits[ASCII_POPUP_DIGIT_COUNT];
    VEC3 pos; // play-area pixels
    uint32_t color;
    TIMER timer;
    bool active;
    uint8_t digit_count;
    uint32_t presentation_generation;
} ASCII_POPUP;

typedef struct {
    ANM_VM glyph;
    ANM_VM digit;
    ASCII_STRING strings[ASCII_STRING_COUNT];
    int32_t string_count;
    uint32_t color;
    float scale_x;
    float scale_y;
    int32_t glyph_width; // pixels at scale 1
    // The next popup slot, which both sides share.
    int32_t next_popup;
    ASCII_POPUP popups[2][ASCII_POPUP_COUNT]; // per SIDE_P1 and SIDE_P2
} ASCII_TEXT;

extern const ASCII_TEXT *const g_AsciiText;

// Adds the update element at priority 1 and draw elements at 0x22, 0x17
// and, for the frame rate, 0x1f. Loads the ASCII font and the capture
// sprites, then initializes the state.
RESULT Ascii_Register(void);

// Clears the strings and P1's popups, as the original does (P2's stay),
// then resets the drawing style and glyphs.
void Ascii_Reset(void);

// Clears both sides' score popups when a match is removed.
void Ascii_ClearPopups(void);

// Formats the measured rate, which the text shows at the bottom of the
// screen while a match plays and the settings show it.
void Ascii_SetFrameRate(float rate);

void Ascii_SetColor(uint32_t color);

// Sets the alpha of the color of the strings queued next.
void Ascii_SetAlpha(uint8_t alpha);

// Copies UTF-8 text with the current style into the queue. Drops strings
// after the first 256. The main draw callback clears the queue.
void Ascii_AddString(VEC3 pos, const char *text);
PRINTF_FORMAT(2, 3)
void Ascii_AddFormat(VEC3 pos, const char *format, ...);

// Starts a popup at pos in the play area of side, SIDE_P1 or SIDE_P2, in
// the next of 100 slots that the two sides share the count of. Negative
// values show one minus sign. Popups move up for 61 frames at the game
// speed.
void Ascii_AddPopup(SIDE_ID side, VEC3 pos, int32_t value, uint32_t color);

// Scales the strings queued next.
void Ascii_SetScale(float x, float y);

// Advances the strings queued next by width pixels a glyph at scale 1.
void Ascii_SetGlyphWidth(int32_t width);
