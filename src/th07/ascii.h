#pragma once

#include "th07/anm.h"

#include "core/base/result.h"
#include "core/base/utils.h"

#include <stdint.h>

// Runs the ASCII text queue, score popups, boss markers, the cherry summary
// and the demo icon, and holds the setting of the menu backgrounds of
// th07/scenes/pause and th07/scenes/game_over. Records atlas glyphs and
// popups into the supplied frame.

#define ASCII_STRING_COUNT 0x100
#define ASCII_POPUP_COUNT 0x2d3
#define ASCII_NORMAL_POPUP_COUNT 0x2d0
#define ASCII_BOSS_MARKER_COUNT 4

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
    uint8_t digits[8]; // least significant first
    VEC3 pos; // screen pixels
    uint32_t color;
    TIMER timer;
    bool active;
    uint8_t digit_count;
    uint32_t presentation_generation;
} ASCII_POPUP;

typedef struct {
    ANM_VM glyph;
    ANM_VM digit;
    // Shows the cherry, its maximum and the cherry toward the border.
    ANM_VM summary;
    ANM_VM summary_digit;
    ANM_VM summary_bomb_icon;
    // Mark each boss's x below the play area, in screen pixels.
    ANM_VM boss_markers[ASCII_BOSS_MARKER_COUNT];
    bool boss_marker_blue[ASCII_BOSS_MARKER_COUNT];
    ASCII_STRING strings[ASCII_STRING_COUNT];
    int32_t string_count;
    char frame_rate[32];
    bool hide_frame_rate;
    char replay_rate[8];
    uint32_t color;
    float scale_x;
    float scale_y;
    bool in_arena;
    bool highlight;
    // The interrupt Ascii_SetSummaryInterrupt sent last.
    int16_t summary_interrupt;
    int32_t glyph_width; // pixels at scale 1
    int32_t next_popup;
    int32_t next_popup2;
    ANM_VM demo_icon;
    ASCII_POPUP popups[ASCII_POPUP_COUNT];
    // Enables the menu background scripts when framebuffer capture is
    // available.
    bool capture_background;
} ASCII_TEXT;

extern const ASCII_TEXT *const g_AsciiText;

// Adds the update element at priority 1 and draw elements at 16 and 11.
// Loads the ASCII font and the capture sprites, then initializes the state
// and starts the summary, boss marker and bomb icon scripts.
RESULT Ascii_Register(void);

// Removes the update and priority-16 draw elements and releases the fonts.
// Keeps the priority-11 draw element until the chain releases it.
void Ascii_Remove(void);

// Clears strings, menus and popups, then resets the drawing style and glyphs.
// Keeps the summary, boss markers, demo icon and capture_background, and
// sends summary_interrupt to the summary again.
void Ascii_Reset(void);

// Updates the frame rate shown at the bottom of the screen.
void Ascii_SetFrameRate(float rate);

void Ascii_SetColor(uint32_t color);

// Draws the strings added next in the highlighted font, which ignores the
// color.
void Ascii_SetHighlight(bool highlight);

// Copies UTF-8 text with the current style into the queue. Drops strings
// after the first 256. The main draw callback clears the queue.
void Ascii_AddString(VEC3 pos, const char *text);
PRINTF_FORMAT(2, 3)
void Ascii_AddFormat(VEC3 pos, const char *format, ...);

// Starts a popup at pos in play-area pixels in the next of the 720
// ordinary slots. Negative values show one minus sign. Popups move up for
// 61 frames of unpaused calcs at the game speed.
void Ascii_AddPopup(VEC3 pos, int32_t value, uint32_t color);

// Starts a popup in the next of the three reserved slots.
void Ascii_AddPopup2(VEC3 pos, int32_t value, uint32_t color);

// Sends interrupt to the summary and keeps it in summary_interrupt.
void Ascii_SetSummaryInterrupt(int16_t interrupt);

// Scales the strings queued next.
void Ascii_SetScale(float x, float y);

// Advances the strings queued next by width pixels a glyph at scale 1.
void Ascii_SetGlyphWidth(int32_t width);

// Draws the strings queued next inside the play area.
void Ascii_SetInArena(bool in_arena);

void Ascii_HideFrameRate(bool hide);

// Turns the menu background scripts on when framebuffer capture is
// available.
void Ascii_EnableBackgroundCapture(bool enabled);

void Ascii_MoveBossMarker(int32_t index, VEC3 pos);

// Draws boss marker index in blue or in its first color.
void Ascii_ColorBossMarker(int32_t index, bool blue);

void Ascii_InterruptBossMarker(int32_t index, int16_t interrupt);
