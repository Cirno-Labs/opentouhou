#include "th05/assets/translator/lists.h"

#include "core/base/log.h"
#include "core/base/string.h"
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

// Edits the comments of one game's tracks, comments[track], as file says.
static RESULT M_EditComments(
    const M_EDIT *const edit, const int32_t tracks,
    FONTS_TEXT comments[][MUSIC_ROOM_COMMENT_LINES])
{
    M_LIST lists[MUSIC_ROOM_TRACKS_MAX + 1] = {};
    char prefixes[MUSIC_ROOM_TRACKS_MAX][8];
    for (int32_t track = 0; track < tracks; track++) {
        snprintf(prefixes[track], sizeof(prefixes[track]), "%d.", track);
        lists[track].prefix = prefixes[track];
        lists[track].count = MUSIC_ROOM_COMMENT_LINES;
    }
    TranslationFile_WarnUnknown(edit->file, lists, M_HasLine);
    for (int32_t track = 0; track < tracks; track++) {
        FONTS_TEXT *const comment = comments[track];
        M_LINES lines;
        MUST(M_EditList(
            edit, prefixes[track], comment, MUSIC_ROOM_COMMENT_LINES, &lines));
        if (lines.count > MUSIC_ROOM_COMMENT_LINES) {
            LOG_WARNING(
                "%s: track %d keeps its first %d comment lines of %d",
                edit->file->path, track, MUSIC_ROOM_COMMENT_LINES, lines.count);
        }
        for (int32_t line = 0; line < MUSIC_ROOM_COMMENT_LINES; line++) {
            memset(&comment[line], 0, sizeof(comment[line]));
            if (line < lines.count) {
                comment[line] = lines.lines[line];
            }
        }
    }
    return OK;
}

RESULT TranslatorLists_ApplyMusicRoom(
    const TRANSLATION *const translation, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, MUSIC_ROOM_ASSETS *const music)
{
    for (int32_t game = 0; game < MUSIC_ROOM_GAMES; game++) {
        char path[32];
        snprintf(path, sizeof(path), "music/_music%d.txt", game);
        const M_EDIT edit = {
            .file = Translation_FindFile(translation, path),
            .font = font,
            .allocator = allocator,
        };
        if (edit.file != nullptr) {
            const int32_t tracks = music->track_counts[game];
            MUST(M_EditComments(&edit, tracks, music->comments[game]));
        }
    }
    return OK;
}

RESULT TranslatorLists_ApplyVerdict(
    const TRANSLATION *const translation, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, VERDICT_DATA *const data)
{
    const M_EDIT edit = {
        .file = Translation_FindFile(translation, "op/_UDE.TXT"),
        .font = font,
        .allocator = allocator,
    };
    if (edit.file == nullptr) {
        return OK;
    }
    const int32_t entries = ARRAY_SIZE(data->commentary);
    const M_LIST lists[] = { { "", entries }, {} };
    TranslationFile_WarnUnknown(edit.file, lists, M_HasLine);
    M_LINES lines;
    MUST(M_EditList(&edit, "", data->commentary, entries, &lines));
    if (lines.count != entries) {
        LOG_WARNING(
            "%s: the edits leave %d commentary entries instead of %d, so "
            "the original entries stay",
            edit.file->path, lines.count, entries);
        return OK;
    }
    memcpy(data->commentary, lines.lines, sizeof(data->commentary));
    return OK;
}

// Warns about each block that file inserts before or after key, which a
// stage title does not take.
static void M_WarnInserts(
    const TRANSLATION_FILE *const file, const char *const key,
    const TRANSLATION_EDIT_KIND kind)
{
    int32_t cursor = -1;
    const TRANSLATION_EDIT *insert =
        TranslationFile_NextInsert(file, key, kind, &cursor);
    while (insert != nullptr) {
        TranslationEdit_Warn(insert, "a stage title takes no inserts");
        insert = TranslationFile_NextInsert(file, key, kind, &cursor);
    }
}

// Edits the three titles of stage's script as file says, and builds their
// glyphs again.
static RESULT M_EditStageTitles(
    const M_EDIT *const edit, GAMEPLAY_STAGE_ASSETS *const stage)
{
    const M_LIST lists[] = { { "", 3 }, {} };
    TranslationFile_WarnUnknown(edit->file, lists, M_HasLine);
    const char **const titles[3] = {
        &stage->script.stage_title,
        &stage->script.stage_song_title,
        &stage->script.boss_song_title,
    };
    for (int32_t i = 0; i < 3; i++) {
        char key[4];
        snprintf(key, sizeof(key), "%d", i);
        M_WarnInserts(edit->file, key, TRANSLATION_EDIT_INSERT_BEFORE);
        M_WarnInserts(edit->file, key, TRANSLATION_EDIT_INSERT_AFTER);
        const TRANSLATION_EDIT *const line =
            TranslationFile_FindEdit(edit->file, key);
        if (line != nullptr) {
            const char *const text = line->kind == TRANSLATION_EDIT_REPLACE
                ? line->replace.text
                : "";
            *titles[i] = Str_DupWith(edit->allocator, text);
        }
        if (line != nullptr && line->kind == TRANSLATION_EDIT_REPLACE) {
            for (int32_t j = 0; j < line->replace.commands.count; j++) {
                const TRANSLATION_COMMAND *const block =
                    &line->replace.commands.items[j];
                TranslationCommand_Warn(block, "a stage title takes no block");
            }
        }
    }
    return Transition_LoadTitles(
        &stage->script, edit->font, edit->allocator, &stage->titles);
}

RESULT TranslatorLists_ApplyStageTitles(
    const TRANSLATION *const translation, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, GAMEPLAY_ASSETS *const gameplay)
{
    for (size_t stage = 0; stage < ARRAY_SIZE(gameplay->stages); stage++) {
        char path[32];
        snprintf(path, sizeof(path), "main/ST0%zu.STD", stage);
        const M_EDIT edit = {
            .file = Translation_FindFile(translation, path),
            .font = font,
            .allocator = allocator,
        };
        if (edit.file != nullptr) {
            MUST(M_EditStageTitles(&edit, &gameplay->stages[stage]));
        }
    }
    return OK;
}
