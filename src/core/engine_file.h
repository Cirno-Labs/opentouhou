#pragma once

#include "core/base/types.h"
#include "core/base/utils.h"
#include "core/config.h"
#include "core/vfs/types.h"

#include <stddef.h>

// Reads the engine config file, a JSON object among a game's files, into
// the game's config struct: its options, and the text that replaces the
// original's.

// Names the engine config file among a game's files.
#define ENGINE_FILE_PATH "opentouhou/engine_config.json"

// Example:
//
// typedef struct {
//     bool wide_rows;
//     const char *font;
//     const char *music_titles[32];
//     const char *comments[32][8];
// } GAME_CONFIG;
//
// static const CONFIG_OPTION m_Options[] = {
//     CONFIG_BOOL(GAME_CONFIG, "layout", "wide_rows", wide_rows, false),
// };
// static const CONFIG_SCHEMA m_Schema =
//     CONFIG_SCHEMA_OF(GAME_CONFIG, m_Options);
//
// static const ENGINE_FILE_TEXT m_Texts[] = {
//     ENGINE_FILE_STRING(GAME_CONFIG, "font", font),
//     ENGINE_FILE_INDEXED(GAME_CONFIG, "music_titles", music_titles),
//     ENGINE_FILE_LINES(GAME_CONFIG, "comments", comments),
// };
// static const ENGINE_FILE_SCHEMA m_FileSchema = {
//     .options = &m_Schema,
//     .texts = m_Texts,
//     .text_count = ARRAY_SIZE(m_Texts),
// };
//
// EngineFile_Load(&m_FileSchema, Host_GetFiles(), &config);
// ...
// EngineFile_Free(&m_FileSchema, &config);

// Describes one text member of the file. An entry the file lacks or holds
// as null is nullptr in the config struct.
typedef struct {
    const char *name;

    // The position of the member's first const char * in the config
    // struct, from offsetof.
    size_t offset;

    // 0 for a single string, or the number of entries in an object keyed
    // by "<n>" from 0.
    int32_t count;

    // 0 for string entries, or the most strings in each entry's array.
    int32_t lines;
} ENGINE_FILE_TEXT;

typedef struct {
    // The options, read from the file as Config_LoadJson reads them.
    const CONFIG_SCHEMA *options;
    const ENGINE_FILE_TEXT *texts;
    int32_t text_count;
} ENGINE_FILE_SCHEMA;

// Releases the texts of config, sets the defaults of its options, then
// reads ENGINE_FILE_PATH of files into it. Never fails: a missing or
// unreadable file, and a bad value, keep the defaults, the latter two with
// a warning.
void EngineFile_Load(
    const ENGINE_FILE_SCHEMA *schema, VFS *files, void *config);

// Sets the defaults of the options of config, releases its texts and sets
// every entry to nullptr.
void EngineFile_Free(const ENGINE_FILE_SCHEMA *schema, void *config);

// The rest of this header is the implementation behind the ENGINE_FILE_
// macros.

// ENGINE_FILE_TYPE_CHECK fails to compile when entry_, an entry of a
// field of type_, is not a const char *.
#define ENGINE_FILE_TYPE_CHECK(type_, entry_)                                  \
    _Generic(&((type_ *)nullptr)->entry_, const char **: (size_t)0)

// Builds an ENGINE_FILE_TEXT for a const char * field.
#define ENGINE_FILE_STRING(type_, name_, field_)                               \
    {                                                                          \
        .name = (name_),                                                       \
        .offset =                                                              \
            offsetof(type_, field_) + ENGINE_FILE_TYPE_CHECK(type_, field_),   \
    }

// Builds an ENGINE_FILE_TEXT for a const char *[] field, keyed "<n>".
#define ENGINE_FILE_INDEXED(type_, name_, field_)                              \
    {                                                                          \
        .name = (name_),                                                       \
        .offset = offsetof(type_, field_)                                      \
            + ENGINE_FILE_TYPE_CHECK(type_, field_[0]),                        \
        .count = ARRAY_SIZE(((type_ *)nullptr)->field_),                       \
    }

// Builds an ENGINE_FILE_TEXT for a const char *[][] field, keyed "<n>",
// each entry an array of lines.
#define ENGINE_FILE_LINES(type_, name_, field_)                                \
    {                                                                          \
        .name = (name_),                                                       \
        .offset = offsetof(type_, field_)                                      \
            + ENGINE_FILE_TYPE_CHECK(type_, field_[0][0]),                     \
        .count = ARRAY_SIZE(((type_ *)nullptr)->field_),                       \
        .lines = ARRAY_SIZE(((type_ *)nullptr)->field_[0]),                    \
    }
