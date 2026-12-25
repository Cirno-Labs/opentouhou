#pragma once

// Draws queued strings with ascii.anm's glyphs (main queue at draw priority
// 0x30, late 0x26, frame rate counter 0x2f; the calc at 4 empties both).
// Also loads text.anm and capture.anm for the menus.

#include "th10/anm.h"

#include "core/base/result.h"
#include "core/base/utils.h"

#include <stdint.h>

#define ASCII_SLOT 2
#define ASCII_CAPTURE_SLOT 3
#define ASCII_STRING_COUNT 0x100
#define ASCII_LATE_STRING_COUNT 0x40
#define ASCII_STRING_SIZE 0x40
// The glyphs of a font, from ' ' on: the small font's follow the normal
// one's.
#define ASCII_FONT_GLYPHS 0x62

typedef enum : int32_t {
    ASCII_FONT_NORMAL, // 14-pixel lines
    ASCII_FONT_SMALL, // 7 pixels a glyph, 9-pixel lines
} ASCII_FONT;

typedef struct {
    char text[ASCII_STRING_SIZE];
    VEC3 pos; // screen pixels
    uint32_t color; // 0xAARRGGBB
    float scale_x;
    float scale_y;
    bool in_play_area; // drawn through the play area's render stage
    ASCII_FONT font;
    bool shadow; // drawn first 2 pixels down and right, in half-alpha black
} ASCII_STRING;

typedef struct {
    // Draws every glyph of both fonts. The port keeps only this VM; the
    // original also sets a second one to the small font's first glyph and
    // never draws it.
    ANM_VM glyph;
    ASCII_STRING strings[ASCII_STRING_COUNT];
    ASCII_STRING late_strings[ASCII_LATE_STRING_COUNT];
    int32_t string_count;
    int32_t late_string_count;
    // What the next string takes.
    uint32_t color;
    float scale_x;
    float scale_y;
    bool in_play_area;
    bool shadow;
    int32_t glyph_advance; // pixels at scale 1
    uint32_t update_count; // the calcs that emptied the queues
    // The sprite that the loading screen started from ascii.anm.
    ANM_ID loading_sprite;
    bool active; // the elements run
    // The rate that the frame rate counter shows, once it has one.
    float frame_rate;
    bool shows_frame_rate;
    bool hides_frame_rate; // the ending runs: the original's mode 14
} ASCII_TEXT;

extern const ASCII_TEXT *const g_AsciiText;

// Loads the three files, sets the glyph up and adds the elements, which do
// nothing until Ascii_Activate.
RESULT Ascii_Register(void);

// Lets the elements run.
void Ascii_Activate(void);

// Starts script of ascii.anm on the primary list at pos and keeps its id as
// the loading screen's sprite, unless that one runs already.
void Ascii_StartLoadingSprite(int32_t script, VEC3 pos);

// Sends interrupt 1 to the loading screen's sprite and its children, which
// fade it out and delete it, and forgets its id (0x00409e50).
void Ascii_StopLoadingSprite(void);

void Ascii_SetColor(uint32_t color);
void Ascii_SetScale(float x, float y);
void Ascii_SetInPlayArea(bool in_play_area);
void Ascii_SetShadow(bool shadow);

// Sets the rate that the frame rate counter at the bottom right shows from
// the next draw on.
void Ascii_SetFrameRate(float rate);

// Hides the frame rate counter from the next draw on, or shows it again:
// the original draws none in its ending, from the calc that sets its mode
// 14 to the one that leaves it.
void Ascii_HideFrameRate(bool hidden);

// Queues text at pos on the main queue, in the normal font. Ignored once
// the queue is full.
void Ascii_AddString(VEC3 pos, const char *text);
PRINTF_FORMAT(2, 3)
void Ascii_AddFormat(VEC3 pos, const char *format, ...);

// Like Ascii_AddFormat, in the small font.
PRINTF_FORMAT(2, 3)
void Ascii_AddFormatSmall(VEC3 pos, const char *format, ...);

// Queues text at pos on the late queue, which has no small font and no
// shadow.
void Ascii_AddLateString(VEC3 pos, const char *text);

// Spawns capture.anm's sprite at layer and copies the play area into it,
// which keeps the frozen stage behind the pause and the game over menus.
ANM_ID Ascii_StartCapture(int32_t layer);
