#pragma once

#include "core/engine_file.h"

#include <stdint.h>

// Declares the text that replaces a game's original text in its engine
// config (core/engine_file.h), for the games with spell cards, stages and
// a music room, and reads it.

// Example:
//
// typedef ENGINE_TEXT(STRING_COUNT, 64, 7) ENGINE_CONFIG_TEXT;
//
// static const ENGINE_FILE_TEXT m_Texts[] = {
//     ENGINE_TEXT_FILE_TEXTS(
//         ENGINE_CONFIG, text, g_StringNames, g_StringDefaults, g_Strings),
// };
// ...
// const char *name = EngineText_Get(
//     config.text.spell_names, 64, card, original);

// Holds the number of music room tunes whose text the engine config can
// replace, and of the lines of a spell card's comment and of a tune's
// comment.
#define ENGINE_TEXT_TUNE_COUNT 32
#define ENGINE_TEXT_SPELL_COMMENT_LINES 2
#define ENGINE_TEXT_COMMENT_ROWS 8

// Holds "font" and the text that replaces the original's, in the markup
// of core/text/render.h, for a game with string_count_ strings,
// spell_count_ spell cards and stage_count_ stages. An entry is nullptr
// where the original's text stays.
//
// - font: "font", the family of the text font
// - strings: "strings" "<name>", per string id
// - spell_names, spell_owners: "spell_names" and "spell_owners" "<card>",
//   from 0
// - spell_comments: "spell_comments" "<card>", an array of lines
// - stage_names: "stage_names" "<stage>", from 1
// - music_titles: "music_titles" "<tune>", from 0
// - music_comments: "music_comments" "<tune>", an array of rows
#define ENGINE_TEXT(string_count_, spell_count_, stage_count_)                 \
    struct {                                                                   \
        const char *font;                                                      \
        const char *strings[string_count_];                                    \
        const char *spell_names[spell_count_];                                 \
        const char *spell_owners[spell_count_];                                \
        const char                                                             \
            *spell_comments[spell_count_][ENGINE_TEXT_SPELL_COMMENT_LINES];    \
        const char *stage_names[(stage_count_) + 1];                           \
        const char *music_titles[ENGINE_TEXT_TUNE_COUNT];                      \
        const char                                                             \
            *music_comments[ENGINE_TEXT_TUNE_COUNT][ENGINE_TEXT_COMMENT_ROWS]; \
    }

// Lists the ENGINE_FILE_TEXTs of field_, an ENGINE_TEXT in type_. The
// strings take their names from names_ and their originals from
// originals_, and live_ is the table of strings that the game reads.
#define ENGINE_TEXT_FILE_TEXTS(type_, field_, names_, originals_, live_)       \
    ENGINE_FILE_STRING(type_, "font", field_.font),                            \
        ENGINE_FILE_LIVE_FORMATS(                                              \
            type_, "strings", field_.strings, names_, originals_, live_),      \
        ENGINE_FILE_INDEXED(type_, "spell_names", field_.spell_names),         \
        ENGINE_FILE_INDEXED(type_, "spell_owners", field_.spell_owners),       \
        ENGINE_FILE_LINES(type_, "spell_comments", field_.spell_comments),     \
        ENGINE_FILE_INDEXED(type_, "stage_names", field_.stage_names),         \
        ENGINE_FILE_INDEXED(type_, "music_titles", field_.music_titles),       \
        ENGINE_FILE_LINES(type_, "music_comments", field_.music_comments)

// Returns entry index of the count entries, or original where index is out
// of range or the entry is nullptr.
const char *EngineText_Get(
    const char *const *entries, int32_t count, int32_t index,
    const char *original);

// Returns line line of entry index of the count entries of lines lines
// each, or original where index or line is out of range or the line is
// nullptr.
const char *EngineText_GetLine(
    const char *const *entries, int32_t count, int32_t lines, int32_t index,
    int32_t line, const char *original);
