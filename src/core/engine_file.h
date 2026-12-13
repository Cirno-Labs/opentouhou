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
//     const char *strings[STRING_COUNT];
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
//     ENGINE_FILE_LIVE_FORMATS(
//         GAME_CONFIG, "strings", strings, g_StringNames, g_StringDefaults,
//         g_Strings),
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

// Describes one text member of the file. With count 0 the member is one
// string. Otherwise it is an object of count entries, keyed by keys or,
// when keys is nullptr, by "<n>" from 0; with lines, each entry is an
// array of up to lines strings. An entry is nullptr in the config struct
// where the file lacks it or holds null.
typedef struct {
    const char *name;
    // The position of the member's first entry in the config struct, a
    // const char *, from offsetof.
    size_t offset;
    int32_t count;
    int32_t lines;
    const char *const *keys; // count names, or nullptr
    // The count original texts, or nullptr. An entry that takes other
    // printf arguments than its original (Str_TakesSameArguments) is left
    // out, with a warning.
    const char *const *originals;
    // The count strings that the game reads, or nullptr. EngineFile_Load
    // sets each to its entry, or to its original where the entry is
    // nullptr; EngineFile_Free sets each to its original.
    const char **live;
} ENGINE_FILE_TEXT;

typedef struct {
    // The options of the file: an option is the member key of the file's
    // object member section, as Config_LoadJson reads it.
    const CONFIG_SCHEMA *options;
    const ENGINE_FILE_TEXT *texts;
    int32_t text_count;
} ENGINE_FILE_SCHEMA;

// Releases the texts of config, sets the defaults of its options, then
// reads ENGINE_FILE_PATH of files into it. Never fails: without the file
// the config holds the defaults and no text. A file that cannot be read
// or parsed, a value of the wrong type or out of range, and a key that a
// member with keys does not name are warnings, and keep the default.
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

// Builds an ENGINE_FILE_TEXT for a const char *[] field of printf formats,
// keyed by keys_, which names every entry; originals_ holds the original
// format of every entry.
#define ENGINE_FILE_FORMATS(type_, name_, field_, keys_, originals_)           \
    {                                                                          \
        .name = (name_),                                                       \
        .offset = offsetof(type_, field_)                                      \
            + ENGINE_FILE_TYPE_CHECK(type_, field_[0]),                        \
        .count = ARRAY_SIZE(((type_ *)nullptr)->field_),                       \
        .keys = (keys_),                                                       \
        .originals = (originals_),                                             \
    }

// Builds an ENGINE_FILE_TEXT for a const char *[] field of printf formats,
// as ENGINE_FILE_FORMATS does, that also sets live_, the table of strings
// that the game reads.
#define ENGINE_FILE_LIVE_FORMATS(                                              \
    type_, name_, field_, keys_, originals_, live_)                            \
    {                                                                          \
        .name = (name_),                                                       \
        .offset = offsetof(type_, field_)                                      \
            + ENGINE_FILE_TYPE_CHECK(type_, field_[0]),                        \
        .count = ARRAY_SIZE(((type_ *)nullptr)->field_),                       \
        .keys = (keys_),                                                       \
        .originals = (originals_),                                             \
        .live = (live_),                                                       \
    }

// Builds an ENGINE_FILE_TEXT for a const char *[] field, keyed by keys_,
// which names every entry.
#define ENGINE_FILE_NAMED(type_, name_, field_, keys_)                         \
    ENGINE_FILE_FORMATS(type_, name_, field_, keys_, nullptr)

// Builds an ENGINE_FILE_TEXT for a const char *[] field, keyed "<n>".
#define ENGINE_FILE_INDEXED(type_, name_, field_)                              \
    ENGINE_FILE_FORMATS(type_, name_, field_, nullptr, nullptr)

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
