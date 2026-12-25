#include "th02/assets/translator/lists.h"

#include "core/base/log.h"
#include "core/base/utils.h"

#include <stdio.h>
#include <string.h>

// Holds the lines of a list while it is edited, with room for the lines
// that inserts add past its size: an ending has up to 100 entries.
#define M_ROOM 128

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

// Edits the MUSIC_ROOM_TRACK_COUNT lists of MUSIC_ROOM_COMMENT_LINES lines
// at comments, the list of each track keyed "<track>.<line>", as edit's
// file says.
static RESULT M_EditComments(
    const M_EDIT *const edit, FONTS_TEXT *const comments)
{
    const int32_t size = MUSIC_ROOM_COMMENT_LINES;
    M_LIST lists[MUSIC_ROOM_TRACK_COUNT + 1] = {};
    char prefixes[MUSIC_ROOM_TRACK_COUNT][8];
    for (int32_t track = 0; track < MUSIC_ROOM_TRACK_COUNT; track++) {
        snprintf(prefixes[track], sizeof(prefixes[track]), "%d.", track);
        lists[track].prefix = prefixes[track];
        lists[track].count = size;
    }
    TranslationFile_WarnUnknown(edit->file, lists, M_HasLine);
    for (int32_t track = 0; track < MUSIC_ROOM_TRACK_COUNT; track++) {
        FONTS_TEXT *const lines = &comments[track * size];
        M_LINES edited;
        MUST(M_EditList(edit, prefixes[track], lines, size, &edited));
        if (edited.count > size) {
            LOG_WARNING(
                "%s: track %d keeps its first %d lines of %d", edit->file->path,
                track, size, edited.count);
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
        .file = Translation_FindFile(translation, "music.txt"),
        .font = font,
        .allocator = allocator,
    };
    if (edit.file == nullptr) {
        return OK;
    }
    return M_EditComments(&edit, &music->comments[0][0]);
}

// Says whether key names an entry of the script at structure.
static bool M_HasEntry(const void *const structure, const char *const key)
{
    const ENDING_TEXT_SCRIPT *const script = structure;
    int32_t entry;
    return Translation_ParseKey(key, 1, &entry) && entry < script->count;
}

// Edits the entries of script, keyed by their numbers, as edit's file
// says. The scenes take the entries by their places, so the edits are
// skipped, with a warning, when they change the count.
static RESULT M_EditScript(
    const M_EDIT *const edit, ENDING_TEXT_SCRIPT *const script)
{
    const int32_t count = script->count;
    M_LINES edited;
    MUST(M_EditList(edit, "", script->lines, count, &edited));
    if (edited.count != count) {
        LOG_WARNING(
            "%s: the edits leave %d entries instead of %d, so the original "
            "entries stay",
            edit->file->path, edited.count, count);
        return OK;
    }
    const size_t size = (size_t)count * sizeof(*edited.lines);
    FONTS_TEXT *const lines = Allocator_Alloc(edit->allocator, size);
    memcpy(lines, edited.lines, size);
    script->lines = lines;
    return OK;
}

// The data files of the endings' story text, by ending.
static const char *const m_StoryPaths[ENDING_STORY_COUNT] = {
    "end1.txt",
    "end2.txt",
};

RESULT TranslatorLists_ApplyEnding(
    const TRANSLATION *const translation, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, ENDING_ASSETS *const ending)
{
    for (size_t i = 0; i < ENDING_STORY_COUNT; i++) {
        const M_EDIT edit = {
            .file = Translation_FindFile(translation, m_StoryPaths[i]),
            .font = font,
            .allocator = allocator,
        };
        if (edit.file != nullptr) {
            ENDING_TEXT_SCRIPT *const story = &ending->story[i];
            TranslationFile_WarnUnknown(edit.file, story, M_HasEntry);
            MUST(M_EditScript(&edit, story));
        }
    }
    const M_EDIT titles = {
        .file = Translation_FindFile(translation, "end3.txt"),
        .font = font,
        .allocator = allocator,
    };
    if (titles.file == nullptr) {
        return OK;
    }
    TranslationFile_WarnUnknown(titles.file, &ending->verdict[0], M_HasEntry);
    for (size_t i = 0; i < ENDING_STORY_COUNT; i++) {
        MUST(M_EditScript(&titles, &ending->verdict[i]));
    }
    return OK;
}
