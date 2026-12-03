#pragma once

#include "th06/anm.h"
#include "th06/screens/pause.h"

#include "core/base/result.h"
#include "core/base/utils.h"

#include <stdint.h>

// Runs the ASCII text queue, score popups, pause menu and continue menu.
// Records atlas glyphs, popups and menu sprites into the supplied frame.
// Framebuffer capture and its background scripts are disabled headless.

#define ASCII_STRING_COUNT 0x100
#define ASCII_POPUP_COUNT 0x203
#define ASCII_NORMAL_POPUP_COUNT 0x200

typedef struct {
    char *text;
    VEC3 pos;
    uint32_t color;
    float scale_x;
    float scale_y;
    bool highlight;
    bool in_arena;
} ASCII_STRING;

typedef struct {
    uint8_t digits[10];
    VEC3 pos;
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
    char frame_rate[32];
    bool hide_frame_rate;
    uint32_t color;
    float scale_x;
    float scale_y;
    bool in_arena;
    bool highlight;
    int32_t next_popup;
    int32_t next_popup2;
    PAUSE_MENU pause_menu;
    PAUSE_MENU continue_menu;
    ASCII_POPUP popups[ASCII_POPUP_COUNT];
    // Enables the menu background scripts when framebuffer capture is
    // available.
    bool capture_background;
} ASCII_TEXT;

extern const ASCII_TEXT *const g_AsciiText;

// Adds the update element at priority 1 and draw elements at 15 and 10.
// Loads the ASCII fonts and capture sprites, then initializes the state.
RESULT Ascii_Register(void);

// Removes the update and priority-15 draw elements and releases the fonts.
// Keeps the priority-10 draw element until the chain releases it.
void Ascii_Remove(void);

// Clears strings, menus and popups, then resets the drawing style and glyphs.
// Keeps capture_background.
void Ascii_Reset(void);

// Updates the frame rate shown at the bottom of the screen.
void Ascii_SetFrameRate(float rate);

void Ascii_SetColor(uint32_t color);

// Draws the strings queued next with the second glyph set in white, as the
// original does with its default color add emulation.
void Ascii_SetHighlight(bool highlight);

// Scales the strings queued next.
void Ascii_SetScale(float x, float y);

// Draws the strings queued next inside the play area.
void Ascii_SetInArena(bool in_arena);

void Ascii_HideFrameRate(bool hide);

// Turns the menu background scripts on when framebuffer capture is
// available.
void Ascii_EnableBackgroundCapture(bool enabled);

// Copies UTF-8 text with the current style into the queue. Drops strings
// after the first 256. The main draw callback clears the queue.
void Ascii_AddString(VEC3 pos, const char *text);
PRINTF_FORMAT(2, 3)
void Ascii_AddFormat(VEC3 pos, const char *format, ...);

// Starts a popup in the next of the 512 ordinary slots. Negative values
// show one minus sign. Popups move up for 61 unpaused calcs.
void Ascii_AddPopup(VEC3 pos, int32_t value, uint32_t color);

// Starts a popup in the next of the three reserved slots.
void Ascii_AddPopup2(VEC3 pos, int32_t value, uint32_t color);
