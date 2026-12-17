#pragma once

#include "th08/anm.h"

#include "core/base/result.h"
#include "core/base/utils.h"

#include <stdint.h>

// Runs the ASCII text queue, score and number popups, boss markers, the
// gauge summary and the demo icon. Records atlas glyphs and popups into
// the supplied frame.

#define ASCII_STRING_COUNT 0x100
#define ASCII_POPUP_COUNT 0x2d3
#define ASCII_NORMAL_POPUP_COUNT 0x2d0
#define ASCII_NUMBER_POPUP_COUNT 0x80
#define ASCII_POPUP_DIGIT_COUNT 12
#define ASCII_BOSS_MARKER_COUNT 4
// Number the slot of capture.anm and its first sprite and script.
// text.anm's are numbered from 0x700; capture.anm's follow its 0x24
// sprites, more than its scripts (test_th08_data.c checks).
#define ASCII_CAPTURE_SLOT 3
#define ASCII_CAPTURE_SPRITE 0x724

// Names how a boss marker is drawn. The flashing states show the bright
// sprite once every 8, 4 or 2 frames and draw as normal between.
typedef enum : uint8_t {
    ASCII_BOSS_MARKER_NORMAL,
    ASCII_BOSS_MARKER_DIMMED, // in red
    ASCII_BOSS_MARKER_FLASH_SLOW,
    ASCII_BOSS_MARKER_FLASH,
    ASCII_BOSS_MARKER_FLASH_FAST,
} ASCII_BOSS_MARKER_STATE;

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
    // Least significant first: digits, or the glyphs of a number popup.
    uint8_t digits[ASCII_POPUP_DIGIT_COUNT];
    VEC3 pos; // screen pixels
    uint32_t color;
    TIMER timer;
    // The text scale when a number popup started.
    float scale_x;
    float scale_y;
    bool active;
    uint8_t digit_count;
    uint32_t presentation_generation;
} ASCII_POPUP;

typedef struct {
    ANM_VM glyph;
    ANM_VM digit;
    ANM_VM number_digit;
    // Shows the gauge between human and youkai: the frame, the marks of
    // its bounds and the needle at its value. The gauge in percent and the
    // point item value are drawn through summary_digit.
    ANM_VM summary;
    ANM_VM summary_min;
    ANM_VM summary_max;
    ANM_VM summary_needle;
    ANM_VM summary_digit;
    ANM_VM summary_bomb_icon; // runs its script but never draws
    // Mark each boss's x below the play area, in screen pixels.
    ANM_VM boss_markers[ASCII_BOSS_MARKER_COUNT];
    ASCII_BOSS_MARKER_STATE boss_marker_states[ASCII_BOSS_MARKER_COUNT];
    ASCII_STRING strings[ASCII_STRING_COUNT];
    int32_t string_count;
    char frame_rate[32];
    // The replay's recorded frame rate at the last measurement of a frame
    // that drew in a replay; shown at the play area's bottom right.
    char replay_rate[8];
    bool hide_frame_rate;
    uint32_t color;
    float scale_x;
    float scale_y;
    bool in_arena;
    bool highlight;
    // The interrupt Ascii_SetSummaryInterrupt sent last.
    int16_t summary_interrupt;
    int32_t glyph_width; // pixels at scale 1
    uint32_t frame_counter; // the calcs run since the font loaded
    int32_t next_popup;
    int32_t next_popup2;
    int32_t next_number_popup;
    ANM_VM demo_icon;
    ASCII_POPUP popups[ASCII_POPUP_COUNT];
    ASCII_POPUP number_popups[ASCII_NUMBER_POPUP_COUNT];
    // While ring_alpha is above 0, darken the play area outside a square
    // of ring_radius around the player by ring_alpha, and draw ring there,
    // scaled to ring_radius.
    int32_t ring_alpha;
    float ring_radius;
    ANM_VM ring; // etama.anm's script 0x69
    // Enables the menu background scripts when framebuffer capture is
    // available.
    bool capture_background;
} ASCII_TEXT;

extern const ASCII_TEXT *const g_AsciiText;

// Adds the update element at priority 1 and draw elements at 20 and 14.
// Loads the ASCII font and the capture sprites, then initializes the state
// and starts the summary, boss marker and bomb icon scripts.
RESULT Ascii_Register(void);

// Clears strings and popups, then resets the drawing style and glyphs.
// Keeps the summary, boss markers, demo icon, next_number_popup and
// capture_background.
void Ascii_Reset(void);

// Starts the summary, boss marker and bomb icon scripts again, with the
// gauge's ends at the session's gauge limits.
void Ascii_StartScripts(void);

// Steps the demo icon and the frame counter calcs times, as the update
// element does in the original's calcs that load a scene. The popups that
// they tick and the scripts that they step are those that the load
// clears and starts again at its end.
void Ascii_RunLoadCalcs(int32_t calcs);

// Updates the frame rate shown at the bottom of the screen.
void Ascii_SetFrameRate(float rate);

// Measures as the original's DrawFps does as a stage's load ends, without
// showing the replay's recorded rate.
void Ascii_MeasureLoad(void);

// Skips DrawFps's measurement while skip is set, as the original does in
// a calc dropped in slow mode.
void Ascii_SkipMeasure(bool skip);

void Ascii_SetColor(uint32_t color);

// Sets the alpha of the color of the strings queued next.
void Ascii_SetAlpha(uint8_t alpha);

// Draws the strings added next in the highlighted font, which ignores the
// color.
void Ascii_SetHighlight(bool highlight);

// Copies UTF-8 text with the current style into the queue. Drops strings
// after the first 256. The main draw callback clears the queue.
void Ascii_AddString(VEC3 pos, const char *text);
PRINTF_FORMAT(2, 3)
void Ascii_AddFormat(VEC3 pos, const char *format, ...);

// Queues as Ascii_AddFormat and returns the length of the text.
PRINTF_FORMAT(2, 3)
int32_t Ascii_AddFormatLen(VEC3 pos, const char *format, ...);

// Starts a popup at pos in play-area pixels in the next of the 720
// ordinary slots. Negative values show one minus sign. Popups move up for
// 61 frames of unpaused calcs at the game speed, drawn in the current text
// scale.
void Ascii_AddPopup(VEC3 pos, int32_t value, uint32_t color);

// Starts a popup in the next of the three reserved slots.
void Ascii_AddPopup2(VEC3 pos, int32_t value, uint32_t color);

// Starts a number popup at pos in play-area pixels, in the next of 128
// slots, in the current text scale: glyph 13, count, and when value is
// above 0 glyph 14, value and glyph 15. Number popups stay in place for 91
// frames.
void Ascii_AddNumberPopup(
    VEC3 pos, int32_t count, int32_t value, uint32_t color);

// Starts a number popup as Ascii_AddNumberPopup that shows for 3 frames,
// moved right by 3.5 pixels a glyph.
void Ascii_AddNumberPopupBrief(
    VEC3 pos, int32_t count, int32_t value, uint32_t color);

// Sends interrupt to the summary sprites and keeps it in summary_interrupt.
void Ascii_SetSummaryInterrupt(int16_t interrupt);

// Draws value in hundredths at pos on the screen at once, in color, as
// the gauge summary draws its percent: a minus, the whole part, a point,
// two smaller decimals, then a percent sign.
void Ascii_DrawPercent(VEC3 pos, int32_t value, uint32_t color);

// Scales the strings queued next and the popups drawn next.
void Ascii_SetScale(float x, float y);

// Advances the strings queued next by width pixels a glyph at scale 1.
void Ascii_SetGlyphWidth(int32_t width);

// Draws the strings queued next inside the play area.
void Ascii_SetInArena(bool in_arena);

void Ascii_HideFrameRate(bool hide);

// Turns the menu background scripts on when framebuffer capture is
// available.
void Ascii_EnableBackgroundCapture(bool enabled);

// Sets ring_alpha and ring_radius.
void Ascii_SetRing(int32_t alpha, float radius);

void Ascii_MoveBossMarker(int32_t index, VEC3 pos);

void Ascii_SetBossMarkerState(int32_t index, ASCII_BOSS_MARKER_STATE state);

void Ascii_InterruptBossMarker(int32_t index, int16_t interrupt);
