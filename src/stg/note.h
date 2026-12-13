#pragma once

#include "core/config.h"

#include <stdint.h>

// Shows translator notes over the screen. Notes change only what is
// drawn.

typedef enum {
    NOTE_VALIGN_TOP,
    NOTE_VALIGN_CENTER,
    NOTE_VALIGN_BOTTOM,
} NOTE_VALIGN;

// Holds the "notes" object of a game's engine config, which the game hands
// to Note_Init. The region is in pixels of the reference
// resolution, which spans the whole screen; notes show only in a region of
// positive size that is smaller than it.
typedef struct {
    bool enabled; // notes show
    // The font weight that replaces the font rule's, or 0 to keep it.
    int32_t font_weight;
    float reference_width;
    float reference_height;
    float region_left;
    float region_top;
    float region_width;
    float region_height;
    // A font rule, "'Face' height width weight quality", whose face the
    // family of Note_Init replaces, or "" for the default font.
    char font_rule[CONFIG_STRING_SIZE];
    int32_t outline_radius; // 0 to 15, 2 by default
    float fade_ms; // 500 by default
    float read_speed; // UTF-8 bytes a second, 35 by default
    int32_t valign; // a NOTE_VALIGN, NOTE_VALIGN_BOTTOM by default
} NOTE_CONFIG;

// Lists the options of the "notes" object for a game's engine config
// schema, where field_ is the game's NOTE_CONFIG member.
#define NOTE_CONFIG_OPTIONS(type_, field_)                                     \
    CONFIG_BOOL(type_, "notes", "enabled", field_.enabled, false),             \
        CONFIG_INT(                                                            \
            type_, "notes", "font_weight", field_.font_weight, 0, 0, 1000),    \
        CONFIG_FLOAT(                                                          \
            type_, "notes", "reference_width", field_.reference_width, 0.0f,   \
            0.0f, 65536.0f),                                                   \
        CONFIG_FLOAT(                                                          \
            type_, "notes", "reference_height", field_.reference_height, 0.0f, \
            0.0f, 65536.0f),                                                   \
        CONFIG_FLOAT(                                                          \
            type_, "notes", "region_left", field_.region_left, 0.0f,           \
            -65536.0f, 65536.0f),                                              \
        CONFIG_FLOAT(                                                          \
            type_, "notes", "region_top", field_.region_top, 0.0f, -65536.0f,  \
            65536.0f),                                                         \
        CONFIG_FLOAT(                                                          \
            type_, "notes", "region_width", field_.region_width, 0.0f, 0.0f,   \
            65536.0f),                                                         \
        CONFIG_FLOAT(                                                          \
            type_, "notes", "region_height", field_.region_height, 0.0f, 0.0f, \
            65536.0f),                                                         \
        CONFIG_STRING(type_, "notes", "font", field_.font_rule, ""),           \
        CONFIG_INT(                                                            \
            type_, "notes", "outline_radius", field_.outline_radius, 2, 0,     \
            15),                                                               \
        CONFIG_FLOAT(                                                          \
            type_, "notes", "fade_ms", field_.fade_ms, 500.0f, 1.0f,           \
            600000.0f),                                                        \
        CONFIG_FLOAT(                                                          \
            type_, "notes", "read_speed", field_.read_speed, 35.0f, 1.0f,      \
            65536.0f),                                                         \
        CONFIG_ENUM(                                                           \
            type_, "notes", "valign", field_.valign, NOTE_VALIGN_BOTTOM,       \
            g_NoteVAligns)

// Names the values of NOTE_CONFIG.valign: "top", "center", "bottom".
extern const char *const g_NoteVAligns[];

// Opens the note font, when config enables notes and gives a region;
// without both, notes do not show. Call after the text font opens. The
// font opens as TextFont_Open (stg/text_font.h) opens font, the family
// that replaces the face of the font rule, or with a nullptr font the face
// of the font rule, else the default font. Without a font, notes do not
// show.
void Note_Init(const NOTE_CONFIG *config, const char *font);

// Releases the notes and the font. Call before the text font closes.
void Note_Shutdown(void);

// Shows the translator note of text: from the first U+0014 to the next
// one or to the end. A text without a note, or with an empty one, changes
// nothing.
void Note_Show(const char *text);

// Hides the shown note.
void Note_Remove(void);

// Draws the shown note over the screen once a tick, after the draw chain.
// A note starts to fade in on the first call that finds it shown in place
// of another note or of none.
//
// A note is drawn at the reference resolution and scaled to the screen,
// white with a black outline. Its lines break between words to fit the
// region's width and are centered; the note is centered in the region and
// aligned by valign. It fades in over fade_ms and stays until Note_Remove.
// A note taller than the region scrolls through it in the time that reading
// its bytes takes, then starts again, counted in ticks of 1000/60
// milliseconds.
void Note_Draw(void);
