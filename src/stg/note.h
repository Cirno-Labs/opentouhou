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

// Holds the "notes" object of a game's engine config. Notes show only in a
// region of positive size that is smaller than the reference resolution.
typedef struct {
    bool enabled;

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

    // The outline radius, 0 to 15, 2 by default.
    int32_t outline_radius;

    // The fade time in milliseconds, 500 by default.
    float fade_ms;

    // The reading speed in UTF-8 bytes per second, 35 by default.
    float read_speed;

    // A NOTE_VALIGN, NOTE_VALIGN_BOTTOM by default.
    int32_t valign;
} NOTE_CONFIG;

// Lists the options of the "notes" object for a game's engine config schema,
// where field_ is the game's NOTE_CONFIG member.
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

// Opens the note font when config enables notes. Call after the text font
// opens. font replaces the face of the font rule, and nullptr keeps that
// face. Without a font, no note shows.
void Note_Init(const NOTE_CONFIG *config, const char *font);

// Releases the notes and the font. Call before the text font closes.
void Note_Shutdown(void);

// Shows the translator note of text, from the first U+0014 to the next one
// or to the end. A text without a note, or with an empty one, changes
// nothing.
void Note_Show(const char *text);

// Hides the shown note.
void Note_Remove(void);

// Draws the shown note once a tick, after the draw chain, and fades a new
// note in. A note taller than the region scrolls through it at read_speed.
void Note_Draw(void);
