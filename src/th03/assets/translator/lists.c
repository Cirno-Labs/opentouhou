#include "th03/assets/translator/lists.h"

#include "th03/session.h"

#include "core/base/log.h"
#include "core/base/utils.h"

#include <stdio.h>
#include <string.h>

// Holds the lines of a list while it is edited, with room for the lines
// that inserts add past its size.
#define M_ROOM 64

typedef struct {
    const TRANSLATION_FILE *file;
    const TEXT_FONT *font;
    const ALLOCATOR *allocator;
} M_EDIT;

typedef struct {
    FONTS_TEXT lines[M_ROOM];
    int32_t count;
} M_LINES;

// Gives the keys of one list: "<prefix><line>" for each line from 0 up to
// count.
typedef struct {
    const char *prefix;
    int32_t count;
} M_LIST;

// Says whether key names a line of one of the lists, which end with a
// list whose prefix is nullptr.
static bool M_HasLine(const void *const structure, const char *const key)
{
    const M_LIST *const lists = structure;
    for (const M_LIST *list = lists; list->prefix != nullptr; list++) {
        const size_t length = strlen(list->prefix);
        int32_t line;
        const bool match = strncmp(key, list->prefix, length) == 0
            && Translation_ParseKey(key + length, 1, &line)
            && line < list->count;
        if (match) {
            return true;
        }
    }
    return false;
}

static RESULT M_AddText(
    const M_EDIT *const edit, M_LINES *const out, const char *const text,
    const TRANSLATION_EDIT *const source)
{
    if (out->count == M_ROOM) {
        TranslationEdit_Warn(source, "too many lines");
        return OK;
    }
    FONTS_TEXT *const line = &out->lines[out->count++];
    return FontAssets_LoadText(edit->font, text, edit->allocator, line);
}

// Adds each text command of commands, source's block, as a line.
static RESULT M_AddBlock(
    const M_EDIT *const edit, M_LINES *const out,
    const TRANSLATION_COMMANDS *const commands,
    const TRANSLATION_EDIT *const source)
{
    for (int32_t i = 0; i < commands->count; i++) {
        const TRANSLATION_COMMAND *const block = &commands->items[i];
        if (block->kind == TRANSLATION_COMMAND_TEXT) {
            MUST(M_AddText(edit, out, block->text, source));
        } else {
            TranslationCommand_Warn(block, "this file takes only text");
        }
    }
    return OK;
}

static RESULT M_AddInserts(
    const M_EDIT *const edit, M_LINES *const out, const char *const key,
    const TRANSLATION_EDIT_KIND kind)
{
    int32_t cursor = -1;
    const TRANSLATION_EDIT *insert =
        TranslationFile_NextInsert(edit->file, key, kind, &cursor);
    while (insert != nullptr) {
        MUST(M_AddBlock(edit, out, &insert->commands, insert));
        insert = TranslationFile_NextInsert(edit->file, key, kind, &cursor);
    }
    return OK;
}

// Writes the count lines at lines, keyed by prefix and edited, into out.
static RESULT M_EditList(
    const M_EDIT *const edit, const char *const prefix,
    const FONTS_TEXT *const lines, const int32_t count, M_LINES *const out)
{
    out->count = 0;
    for (int32_t i = 0; i < count; i++) {
        char key[32];
        snprintf(key, sizeof(key), "%s%d", prefix, i);
        MUST(M_AddInserts(edit, out, key, TRANSLATION_EDIT_INSERT_BEFORE));
        const TRANSLATION_EDIT *const line =
            TranslationFile_FindEdit(edit->file, key);
        if (line == nullptr) {
            if (out->count < M_ROOM) {
                out->lines[out->count++] = lines[i];
            }
        } else if (line->kind == TRANSLATION_EDIT_REPLACE) {
            MUST(M_AddText(edit, out, line->replace.text, line));
            MUST(M_AddBlock(edit, out, &line->replace.commands, line));
        }
        MUST(M_AddInserts(edit, out, key, TRANSLATION_EDIT_INSERT_AFTER));
    }
    return OK;
}

// The most entries in one data file: the music room's tracks. The winner
// messages of a character are fewer.
#define M_ENTRIES MUSIC_ROOM_TRACK_COUNT

// Edits the count lists of size lines at entries, the list of each entry
// keyed "<entry>.<line>", as edit's file says. name says what an entry
// is, for the warning about lines past size.
static RESULT M_EditEntries(
    const M_EDIT *const edit, const char *const name, const int32_t count,
    const int32_t size, FONTS_TEXT *const entries)
{
    M_LIST lists[M_ENTRIES + 1] = {};
    char prefixes[M_ENTRIES][8];
    for (int32_t entry = 0; entry < count; entry++) {
        snprintf(prefixes[entry], sizeof(prefixes[entry]), "%d.", entry);
        lists[entry].prefix = prefixes[entry];
        lists[entry].count = size;
    }
    TranslationFile_WarnUnknown(edit->file, lists, M_HasLine);
    for (int32_t entry = 0; entry < count; entry++) {
        FONTS_TEXT *const lines = &entries[entry * size];
        M_LINES edited;
        MUST(M_EditList(edit, prefixes[entry], lines, size, &edited));
        if (edited.count > size) {
            LOG_WARNING(
                "%s: %s %d keeps its first %d lines of %d", edit->file->path,
                name, entry, size, edited.count);
        }
        for (int32_t line = 0; line < size; line++) {
            memset(&lines[line], 0, sizeof(lines[line]));
            if (line < edited.count) {
                lines[line] = edited.lines[line];
            }
        }
    }
    return OK;
}

RESULT TranslatorLists_ApplyMusicRoom(
    const TRANSLATION *const translation, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, MUSIC_ROOM_ASSETS *const music)
{
    const M_EDIT edit = {
        .file = Translation_FindFile(translation, "MUSIC.TXT"),
        .font = font,
        .allocator = allocator,
    };
    if (edit.file == nullptr) {
        return OK;
    }
    return M_EditEntries(
        &edit, "track", MUSIC_ROOM_TRACK_COUNT, MUSIC_ROOM_COMMENT_LINES,
        &music->comments[0][0]);
}

RESULT TranslatorLists_ApplyWinner(
    const TRANSLATION *const translation, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, WINNER_ASSETS *const winner)
{
    for (int32_t character = 0; character < CHARACTER_COUNT; character++) {
        char path[16];
        snprintf(path, sizeof(path), "@%02dTX.TXT", character);
        const M_EDIT edit = {
            .file = Translation_FindFile(translation, path),
            .font = font,
            .allocator = allocator,
        };
        if (edit.file != nullptr) {
            FONTS_TEXT *const messages = &winner->messages[character][0][0];
            const int32_t count = ARRAY_SIZE(winner->messages[character]);
            const int32_t size = ARRAY_SIZE(winner->messages[character][0]);
            MUST(M_EditEntries(&edit, "message", count, size, messages));
        }
    }
    return OK;
}
