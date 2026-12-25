#pragma once

#include "core/engine_file.h"

#include <stdint.h>

// Declares the text that replaces a game's spell card, stage and music room
// text in its engine config (core/engine_file.h).

// Example:
// typedef ENGINE_TEXT(64, 7) ENGINE_CONFIG_TEXT;
// static const ENGINE_FILE_TEXT m_Texts[] = {
//     ENGINE_TEXT_FILE_TEXTS(ENGINE_CONFIG, text),
// };
// ...
// const char *name = EngineText_Get(
//     config.text.spell_names, 64, card, original);

// Hold the number of tunes whose text the config can replace, and the
// number of lines in a spell card's comment and in a tune's comment.
#define ENGINE_TEXT_TUNE_COUNT 32
#define ENGINE_TEXT_SPELL_COMMENT_LINES 2
#define ENGINE_TEXT_COMMENT_ROWS 8

// Holds "font", the family of the text font, and the text that replaces
// the original's, in the markup of core/text/render.h, for a game with
// spell_count_ spell cards and stage_count_ stages. An entry is nullptr
// where the original's text stays.
//
// Each array holds the entries of the key of the same name, indexed by
// card, stage or tune. Cards and tunes count from 0, and stages from 1.
// spell_comments and music_comments hold an array of lines per entry.
#define ENGINE_TEXT(spell_count_, stage_count_)                                \
    struct {                                                                   \
        const char *font;                                                      \
        const char *spell_names[spell_count_];                                 \
        const char *spell_owners[spell_count_];                                \
        const char                                                             \
            *spell_comments[spell_count_][ENGINE_TEXT_SPELL_COMMENT_LINES];    \
        const char *stage_names[(stage_count_) + 1];                           \
        const char *music_titles[ENGINE_TEXT_TUNE_COUNT];                      \
        const char                                                             \
            *music_comments[ENGINE_TEXT_TUNE_COUNT][ENGINE_TEXT_COMMENT_ROWS]; \
    }

// Lists the ENGINE_FILE_TEXTs of field_, an ENGINE_TEXT in type_.
#define ENGINE_TEXT_FILE_TEXTS(type_, field_)                                  \
    ENGINE_FILE_STRING(type_, "font", field_.font),                            \
        ENGINE_FILE_INDEXED(type_, "spell_names", field_.spell_names),         \
        ENGINE_FILE_INDEXED(type_, "spell_owners", field_.spell_owners),       \
        ENGINE_FILE_LINES(type_, "spell_comments", field_.spell_comments),     \
        ENGINE_FILE_INDEXED(type_, "stage_names", field_.stage_names),         \
        ENGINE_FILE_INDEXED(type_, "music_titles", field_.music_titles),       \
        ENGINE_FILE_LINES(type_, "music_comments", field_.music_comments)

// Returns entry index of the count entries. Returns original when index is
// out of range or the entry is nullptr.
const char *EngineText_Get(
    const char *const *entries, int32_t count, int32_t index,
    const char *original);

// Returns line line of entry index, for entries of lines lines each.
// Returns original when index or line is out of range or the line is
// nullptr.
const char *EngineText_GetLine(
    const char *const *entries, int32_t count, int32_t lines, int32_t index,
    int32_t line, const char *original);
