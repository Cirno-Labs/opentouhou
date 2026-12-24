#include "core/mods.h"

#include "thcrap/anm_image.h"
#include "thcrap/game.h"
#include "thcrap/patch.h"
#include "thcrap/script_diff.h"

#include "core/base/arena.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/engine_file.h"
#include "core/image.h"
#include "core/io/locale.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "core/json.h"
#include "core/text/text_overlay.h"
#include "core/text/translation.h"
#include "core/vfs.h"
#include "core/vfs/normalize.h"

#include <stdio.h>
#include <string.h>

// Loads thcrap patches as a game's mods: their files under the game's own
// names, a translation.txt of the strings they translate, and an engine config
// file of the rest: other text, the font, notes and nmlgc/base_tsa's layout.

#define M_ARENA_CAPACITY (64 * 1024 * 1024)
#define M_DIFF_ARENA_CAPACITY (16 * 1024 * 1024)
#define M_FONT_DIR "opentouhou/fonts"
#define M_BASE_TSA_PATCH "nmlgc/base_tsa"
#define M_NUMBERED_TITLE "Music Room Numbered Title"
#define M_IMAGE_BASE 0x400000 // of every retail executable
#define M_KEY_SIZE 32
#define M_SPELL_COMMENT_LINES 2
#define M_TUNE_COUNT 32
#define M_COMMENT_ROWS 8
#define M_MAX_LOCALES 8

// Name the number members of thcrap's "tlnotes" setting that keep their
// names.
static const char *const m_NoteNumbers[] = {
    "outline_radius",
    "fade_ms",
    "read_speed",
};

// Name the text members of the same setting that keep their names.
static const char *const m_NoteStrings[] = { "font", "valign" };

// Holds the format of a numbered title when patches give none.
static const char m_DefaultNumberedTitle[] = "%d %s";

// Adds the member "<n>" of object with text.
static void M_PutAt(
    JSON_VALUE *const object, const int32_t n, const char *const text,
    const ALLOCATOR *const allocator)
{
    char key[M_KEY_SIZE];
    snprintf(key, sizeof(key), "%d", n);
    Json_Put(object, key, Json_NewString(text, allocator), allocator);
}

// Returns the text of key in object: a string, or the first line of an
// array of strings.
static const char *M_GetText(const JSON_VALUE *const object, const char *key)
{
    const JSON_VALUE *const value = Json_Get(object, key);
    if (value != nullptr && value->type == JSON_ARRAY) {
        return Json_GetString(Json_At(value, 0), nullptr);
    }
    return Json_GetString(value, nullptr);
}

// Writes text to writer in the escapes of a TEXT_OVERLAY_SUFFIX overlay.
static void M_WriteEscaped(WRITER *const writer, const char *const text)
{
    for (const char *c = text; *c != '\0'; c++) {
        switch (*c) {
        case '\n':
            Writer_WriteBytes(writer, "\\n", 2);
            break;
        case '\t':
            Writer_WriteBytes(writer, "\\t", 2);
            break;
        case '\r':
            Writer_WriteBytes(writer, "\\r", 2);
            break;
        case '\\':
            Writer_WriteBytes(writer, "\\\\", 2);
            break;
        default:
            Writer_WriteU8(writer, (uint8_t)*c);
        }
    }
}

// Writes text to writer as plain text, in the escapes of an overlay.
static void M_WritePlain(WRITER *const writer, const char *const text)
{
    char *const plain = Patch_PlainText(text);
    M_WriteEscaped(writer, plain);
    Mem_Free(plain);
}

// Writes one line of the [strings] section of a TRANSLATION_PATH: key, " = "
// and text as plain text, in the escapes of that format. A '#' and the
// spaces at the ends of the text are escaped too, so that it reads back
// whole.
static void M_WriteEntry(
    WRITER *const writer, const char *const key, const char *const text)
{
    char *const plain = Patch_PlainText(text);
    const size_t length = strlen(plain);
    size_t first = 0;
    while (first < length && plain[first] == ' ') {
        first++;
    }
    size_t last = length;
    while (last > first && plain[last - 1] == ' ') {
        last--;
    }
    Writer_WriteBytes(writer, key, strlen(key));
    Writer_WriteBytes(writer, " = ", 3);
    for (size_t i = 0; i < length; i++) {
        const char c = plain[i];
        if (c == ' ' && (i < first || i >= last)) {
            Writer_WriteBytes(writer, "\\s", 2);
        } else if (c == '#') {
            Writer_WriteBytes(writer, "\\#", 2);
        } else {
            const char one[] = { c, '\0' };
            M_WriteEscaped(writer, one);
        }
    }
    Writer_WriteU8(writer, '\n');
    Mem_Free(plain);
}

// Writes an entry for every string member of the stringdefs.js of the game
// directory, under its own key.
static void M_WriteStringsByKey(
    WRITER *const writer, const PATCH_STACK *const stack)
{
    ARENA arena;
    Arena_Create(&arena, "thcrap stringdefs", M_DIFF_ARENA_CAPACITY);
    const JSON_VALUE *const definitions = Patch_LoadJson(
        stack, PATCH_GAME_DIR, "stringdefs.js", Arena_Allocator(&arena));
    const bool listed =
        definitions != nullptr && definitions->type == JSON_OBJECT;
    const int32_t count = listed ? definitions->object.count : 0;
    for (int32_t i = 0; i < count; i++) {
        const JSON_MEMBER *const member = &definitions->object.members[i];
        const char *const text = Json_GetString(member->value, nullptr);
        if (text == nullptr) {
            LOG_WARNING("stringdefs.js: %s skipped: no string", member->key);
            continue;
        }
        M_WriteEntry(writer, member->key, text);
    }
    Arena_Free(&arena);
}

// Returns the TRANSLATION_PATH of the mods, size bytes from the heap: a
// [strings] section with, per string name, the text of stringlocs.js or
// stringdefs.js, as plain text, for the strings that strings translates. A
// game with strings_by_key takes every entry of the stringdefs.js of its
// game directory instead.
static uint8_t *M_BuildStrings(
    const THCRAP_GAME *const game, const PATCH_STACK *const stack,
    const PATCH_STRINGS *const strings, size_t *const size)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, TRANSLATION_PATH);
    Writer_WriteBytes(&writer, "[strings]\n", 10);
    if (game->strings_by_key) {
        M_WriteStringsByKey(&writer, stack);
    }
    for (int32_t i = 0; i < game->string_count; i++) {
        const THCRAP_STRING *const string = &game->strings[i];
        const char *const text = string->key != nullptr
            ? Patch_Translate(strings, string->key, nullptr)
            : Patch_TranslateAt(strings, string->address, nullptr);
        if (text != nullptr) {
            M_WriteEntry(&writer, string->name, text);
        }
    }
    uint8_t *const bytes = Writer_TakeBuffer(&writer, size);
    Result_Ignore(Writer_Close(&writer));
    return bytes;
}

// Adds the object key with the text of every member of source whose key
// is a whole number of at least first, under that number.
static void M_PutNumbered(
    JSON_VALUE *const config, const char *const key,
    const JSON_VALUE *const source, const int32_t first,
    const ALLOCATOR *const allocator)
{
    JSON_VALUE *const object =
        Json_Put(config, key, Json_NewObject(allocator), allocator);
    const bool listed = source != nullptr && source->type == JSON_OBJECT;
    const int32_t count = listed ? source->object.count : 0;
    for (int32_t i = 0; i < count; i++) {
        const char *const name = source->object.members[i].key;
        const char *const text = M_GetText(source, name);
        uint32_t n = 0;
        if (Str_ParseU32(name, &n) && n >= (uint32_t)first && text != nullptr) {
            M_PutAt(object, (int32_t)n, text, allocator);
        }
    }
}

// Adds "spell_owners" "<card>" and "spell_comments" "<card>", an array
// of lines 0 and 1, from spellcomments.js, whose comment_1 gives the
// lines, a line past the comment empty.
static void M_PutSpellComments(
    JSON_VALUE *const config, const JSON_VALUE *const comments,
    const ALLOCATOR *const allocator)
{
    const bool listed = comments != nullptr && comments->type == JSON_OBJECT;
    const int32_t count = listed ? comments->object.count : 0;
    JSON_VALUE *const owners =
        Json_Put(config, "spell_owners", Json_NewObject(allocator), allocator);
    JSON_VALUE *const texts = Json_Put(
        config, "spell_comments", Json_NewObject(allocator), allocator);
    for (int32_t i = 0; i < count; i++) {
        const JSON_MEMBER *const card = &comments->object.members[i];
        const char *const owner =
            Json_GetString(Json_Get(card->value, "owner"), nullptr);
        if (owner != nullptr) {
            Json_Put(
                owners, card->key, Json_NewString(owner, allocator), allocator);
        }
        const JSON_VALUE *const lines = Json_Get(card->value, "comment_1");
        if (lines == nullptr || lines->type != JSON_ARRAY) {
            continue;
        }
        JSON_VALUE *const rows =
            Json_Put(texts, card->key, Json_NewArray(allocator), allocator);
        for (int32_t line = 0; line < M_SPELL_COMMENT_LINES; line++) {
            const char *const text = Json_GetString(Json_At(lines, line), "");
            Json_Add(rows, Json_NewString(text, allocator), allocator);
        }
    }
}

// Returns the theme of track, from 1, in themes.js, or nullptr.
static const char *M_GetTheme(
    const JSON_VALUE *const themes, const THCRAP_GAME *const game,
    const int32_t track)
{
    char key[M_KEY_SIZE];
    snprintf(key, sizeof(key), "%s_%02d", game->id, track);
    return Json_GetString(Json_Get(themes, key), nullptr);
}

// Adds "music_titles" "<tune>", from 0: the theme of track tune + 1 in
// themes.js.
static void M_PutTitles(
    JSON_VALUE *const config, const THCRAP_GAME *const game,
    const JSON_VALUE *const themes, const ALLOCATOR *const allocator)
{
    JSON_VALUE *const titles =
        Json_Put(config, "music_titles", Json_NewObject(allocator), allocator);
    for (int32_t tune = 0; tune < M_TUNE_COUNT; tune++) {
        const char *const theme = M_GetTheme(themes, game, tune + 1);
        if (theme != nullptr) {
            M_PutAt(titles, tune, theme, allocator);
        }
    }
}

// Holds what M_PutComments reads.
typedef struct {
    const THCRAP_GAME *game;
    const JSON_VALUE *themes; // themes.js
    const JSON_VALUE *comments; // musiccmt.js
    const PATCH_STRINGS *strings;
    int32_t first_row;
} M_COMMENTS;

// Adds "music_comments" from musiccmt.js. Its rows fill the tune's comment
// rows from first_row on; the rows above are null and keep the original
// text.
static void M_PutComments(
    JSON_VALUE *const config, const M_COMMENTS *const from,
    const ALLOCATOR *const allocator)
{
    const char *const format = Patch_Translate(
        from->strings, M_NUMBERED_TITLE, m_DefaultNumberedTitle);
    const bool numbered = format != m_DefaultNumberedTitle;
    JSON_VALUE *const all = Json_Put(
        config, "music_comments", Json_NewObject(allocator), allocator);
    for (int32_t tune = 0; tune < M_TUNE_COUNT; tune++) {
        char tune_key[M_KEY_SIZE];
        snprintf(tune_key, sizeof(tune_key), "%d", tune + 1);
        const JSON_VALUE *const rows = Json_Get(from->comments, tune_key);
        if (rows == nullptr || rows->type != JSON_ARRAY) {
            continue;
        }
        const char *const theme =
            M_GetTheme(from->themes, from->game, tune + 1);
        const char *const title = theme != nullptr ? theme : "";
        char key[M_KEY_SIZE];
        snprintf(key, sizeof(key), "%d", tune);
        JSON_VALUE *const shown_rows =
            Json_Put(all, key, Json_NewArray(allocator), allocator);
        for (int32_t row = 0; row < from->first_row; row++) {
            Json_Add(shown_rows, Json_NewString(nullptr, allocator), allocator);
        }
        for (int32_t row = from->first_row; row < M_COMMENT_ROWS; row++) {
            const JSON_VALUE *const value =
                Json_At(rows, row - from->first_row);
            const char *const text = Json_GetString(value, "");
            char *shown = nullptr;
            if (strcmp(text, "@") != 0) {
                shown = Str_Dup(text);
            } else if (numbered) {
                shown = Str_Format(format, tune + 1, title);
            } else {
                shown = Str_Dup(title);
            }
            Json_Add(shown_rows, Json_NewString(shown, allocator), allocator);
            Mem_Free(shown);
        }
    }
}

// Adds the members first and second of object from the pair of two
// numbers of tlnotes key, when it has one.
static void M_PutPair(
    JSON_VALUE *const object, const JSON_VALUE *const notes,
    const char *const key, const char *const first, const char *const second,
    const ALLOCATOR *const allocator)
{
    const JSON_VALUE *const pair = Json_Get(notes, key);
    if (pair == nullptr) {
        return;
    }
    const bool numbers = pair->type == JSON_ARRAY && pair->array.count == 2
        && Json_At(pair, 0)->type == JSON_NUMBER
        && Json_At(pair, 1)->type == JSON_NUMBER;
    if (!numbers) {
        LOG_WARNING("tlnotes: %s must be two numbers", key);
        return;
    }
    const double first_number = Json_GetNumber(Json_At(pair, 0), 0.0);
    const double second_number = Json_GetNumber(Json_At(pair, 1), 0.0);
    Json_Put(object, first, Json_NewNumber(first_number, allocator), allocator);
    Json_Put(
        object, second, Json_NewNumber(second_number, allocator), allocator);
}

// Adds the "notes" object from thcrap's "tlnotes" setting: the region
// pairs become the region members of NOTE_CONFIG (stg/note.h), and font,
// outline_radius, fade_ms, read_speed and valign keep their names.
// Values of the wrong type are left for the engine config to refuse.
static void M_PutNotes(
    JSON_VALUE *const config, const JSON_VALUE *const notes,
    const ALLOCATOR *const allocator)
{
    if (notes == nullptr) {
        return;
    }
    JSON_VALUE *const object =
        Json_Put(config, "notes", Json_NewObject(allocator), allocator);
    M_PutPair(
        object, notes, "reference_resolution", "reference_width",
        "reference_height", allocator);
    M_PutPair(
        object, notes, "region_topleft", "region_left", "region_top",
        allocator);
    M_PutPair(
        object, notes, "region_size", "region_width", "region_height",
        allocator);
    for (size_t i = 0; i < ARRAY_SIZE(m_NoteNumbers); i++) {
        const JSON_VALUE *const value = Json_Get(notes, m_NoteNumbers[i]);
        if (value != nullptr && value->type == JSON_NUMBER) {
            const double number = Json_GetNumber(value, 0.0);
            Json_Put(
                object, m_NoteNumbers[i], Json_NewNumber(number, allocator),
                allocator);
        }
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_NoteStrings); i++) {
        const char *const text =
            Json_GetString(Json_Get(notes, m_NoteStrings[i]), nullptr);
        if (text != nullptr) {
            Json_Put(
                object, m_NoteStrings[i], Json_NewString(text, allocator),
                allocator);
        }
    }
}

// Holds the tree that M_MergeFile merges files into.
typedef struct {
    JSON_VALUE *root;
    const ALLOCATOR *allocator;
} M_MERGE;

// Merges the JSON object that reader holds into the M_MERGE user. A file
// that does not parse is left out, with a log line.
static RESULT M_MergeFile(void *const user, READER *const reader)
{
    const M_MERGE *const merge = user;
    const size_t size = Reader_Remaining(reader);
    char *const text = Reader_ReadAlloc(reader, size, &g_HeapAllocator);
    JSON_VALUE *layer = nullptr;
    if (Result_Log(Reader_Result(reader), LOG_LEVEL_WARNING)) {
        const RESULT parsed = Json_Parse(text, size, merge->allocator, &layer);
        Result_Log(
            Result_Prefix(parsed, "%s", ENGINE_FILE_PATH), LOG_LEVEL_WARNING);
    }
    Mem_Free(text);
    Json_Merge(merge->root, layer, merge->allocator);
    return OK;
}

// Merges the ENGINE_FILE_PATH of files, when it has one, into merge.
static void M_MergeDataFile(M_MERGE *const merge, VFS *const files)
{
    if (!Vfs_Exists(files, ENGINE_FILE_PATH)) {
        return;
    }
    READER reader;
    const RESULT opened =
        Vfs_Open(files, ENGINE_FILE_PATH, VFS_IN_MEMORY, &reader);
    if (Result_Log(opened, LOG_LEVEL_WARNING)) {
        Result_Ignore(M_MergeFile(merge, &reader));
        Reader_Close(&reader);
    }
}

// Returns whether nmlgc/base_tsa is in patches.
static bool M_HasBaseTsa(const PATCH_STACK *const patches)
{
    for (int32_t i = 0; i < Patch_GetCount(patches); i++) {
        if (strcmp(Patch_Get(patches, i)->id, M_BASE_TSA_PATCH) == 0) {
            return true;
        }
    }
    return false;
}

// Returns the tree of text from allocator, or nullptr with a log line
// naming origin when it fails to parse.
static JSON_VALUE *M_Parse(
    const char *const text, const char *const origin,
    const ALLOCATOR *const allocator)
{
    JSON_VALUE *root = nullptr;
    const RESULT result = Json_Parse(text, strlen(text), allocator, &root);
    Result_Log(Result_Prefix(result, "%s", origin), LOG_LEVEL_ERROR);
    return root;
}

// Returns the engine config file of the mods, size bytes from the heap:
// - "font" (thcrap's "font" setting), "spell_names" "<card>"
//   (spells.js), "spell_owners" and "spell_comments" (spellcomments.js),
//   "stage_names" "<stage>" from 1 (stages.js), "music_titles" and
//   "music_comments" (themes.js, musiccmt.js) and "notes" (thcrap's
//   "tlnotes" setting);
// - over them the members of game->base_tsa_config, when nmlgc/base_tsa is
//   in patches; then the rows of musiccmt.js start at
//   game->base_tsa_comment_row, and the rows above it are null;
// - over them every patch's ENGINE_FILE_PATH, in the order in which the
//   patches apply;
// - last the ENGINE_FILE_PATH of files, the game's data files.
// Never fails: a file that is missing or broken gives nothing.
static uint8_t *M_BuildConfig(
    const PATCH_STACK *const patches, const THCRAP_GAME *const game,
    const PATCH_STRINGS *const strings, VFS *const files, size_t *const size)
{
    ARENA arena;
    Arena_Create(&arena, "thcrap", M_ARENA_CAPACITY);
    const ALLOCATOR *const allocator = Arena_Allocator(&arena);
    JSON_VALUE *const config = Json_NewObject(allocator);

    const JSON_VALUE *const settings = Patch_LoadSettings(patches, allocator);
    const char *const font =
        Json_GetString(Json_Get(settings, "font"), nullptr);
    if (font != nullptr) {
        Json_Put(config, "font", Json_NewString(font, allocator), allocator);
    }
    const JSON_VALUE *const spells =
        Patch_LoadJson(patches, PATCH_GAME_DIR, "spells.js", allocator);
    M_PutNumbered(config, "spell_names", spells, 0, allocator);
    const JSON_VALUE *const spell_comments =
        Patch_LoadJson(patches, PATCH_GAME_DIR, "spellcomments.js", allocator);
    M_PutSpellComments(config, spell_comments, allocator);
    const JSON_VALUE *const stages =
        Patch_LoadJson(patches, PATCH_GAME_DIR, "stages.js", allocator);
    M_PutNumbered(config, "stage_names", stages, 1, allocator);
    const bool has_base_tsa = M_HasBaseTsa(patches);
    const M_COMMENTS comments = {
        .game = game,
        .themes = Patch_LoadJson(patches, PATCH_ROOT, "themes.js", allocator),
        .comments =
            Patch_LoadJson(patches, PATCH_GAME_DIR, "musiccmt.js", allocator),
        .strings = strings,
        .first_row = has_base_tsa ? game->base_tsa_comment_row : 0,
    };
    M_PutTitles(config, game, comments.themes, allocator);
    M_PutComments(config, &comments, allocator);
    M_PutNotes(config, Json_Get(settings, "tlnotes"), allocator);

    M_MERGE merge = { .root = config, .allocator = allocator };
    if (has_base_tsa && game->base_tsa_config != nullptr) {
        const JSON_VALUE *const layout =
            M_Parse(game->base_tsa_config, M_BASE_TSA_PATCH, allocator);
        Json_Merge(merge.root, layout, allocator);
    }
    const RESULT visited =
        Patch_VisitFiles(patches, ENGINE_FILE_PATH, M_MergeFile, &merge);
    Result_Log(visited, LOG_LEVEL_WARNING);
    M_MergeDataFile(&merge, files);

    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, ENGINE_FILE_PATH);
    Json_Write(merge.root, &writer);
    uint8_t *const bytes = Writer_TakeBuffer(&writer, size);
    Result_Ignore(Writer_Close(&writer));
    Arena_Free(&arena);
    return bytes;
}

// Serves the mods of a patch stack, which it owns, to the game's VFS under
// the game's own names:
// - each file as the source of Patch_CreateSource has it, retried by
//   ThcrapGame_GetFallback's name;
// - an ANM file of a game that embeds its images as the file below this
//   source, a patch's own or the game's, with every patch's image of an
//   embedded image's name laid over that image, as ThcrapAnmImage_Lay
//   does, in the order in which the patches apply;
// - a dialogue or ending file with a jdiff as the file below this source
//   with the jdiff applied;
// - the TEXT_OVERLAY_SUFFIX overlay of a data file with a jdiff, as
//   M_OpenOverlay writes it;
// - each font file of the patches below M_FONT_DIR, the last of a name;
// - ENGINE_FILE_PATH as M_BuildConfig built it;
// - TRANSLATION_PATH as M_BuildStrings built it.
typedef struct {
    VFS_SOURCE base;
    VFS_SOURCE *patch_files; // from Patch_CreateSource
    PATCH_STACK *stack;
    const THCRAP_GAME *game;
    VFS *files; // the VFS that mounts this source
    uint8_t *config;
    size_t config_size;
    uint8_t *texts; // TRANSLATION_PATH
    size_t texts_size;
    bool reading_below; // M_ReadBelow is reading the file below
} M_SOURCE;

// Tells what a jdiff patches.
typedef enum {
    M_SCRIPT_NONE,
    M_SCRIPT_DIALOGUE,
    M_SCRIPT_ENDING,
} M_SCRIPT;

// Reads every dialogue file whose texts decrypt with text_key.
static MSG_LIMITS M_GetMsgLimits(const uint8_t text_key)
{
    return (MSG_LIMITS) {
        .last_op = UINT8_MAX,
        .song_count = INT32_MAX,
        .song_stops = true,
        .side_count = INT16_MAX,
        .interrupt_count = INT16_MAX,
        .text_key = text_key,
    };
}

// Returns the name that the patch files have path under, or nullptr.
static const char *M_FindName(
    const M_SOURCE *const source, const char *const path)
{
    VFS_SOURCE *const patch_files = source->patch_files;
    if (patch_files->funcs->contains(patch_files, path)) {
        return path;
    }
    const char *const name = ThcrapGame_GetFallback(source->game, path);
    if (name != nullptr && patch_files->funcs->contains(patch_files, name)) {
        return name;
    }
    return nullptr;
}

// Returns the kind of script that a jdiff of the game file at path patches.
static M_SCRIPT M_GetScriptKind(
    const THCRAP_GAME *const game, const char *const path)
{
    if (Str_EndsWith(path, ".end")) {
        return M_SCRIPT_ENDING;
    }
    const char *const slash = strrchr(path, '/');
    const char *const name = slash != nullptr ? slash + 1 : path;
    const bool in_container =
        game->msg_suffix != nullptr && Str_EndsWith(name, game->msg_suffix);
    if (game->write_ending != nullptr && in_container
        && Str_StartsWith(name, game->ending_prefix)) {
        return M_SCRIPT_ENDING;
    }
    if (game->write_dialogue != nullptr && in_container) {
        return M_SCRIPT_DIALOGUE;
    }
    if (game->msg_format != nullptr && Str_StartsWith(name, "msg")
        && Str_EndsWith(name, ".dat")) {
        return M_SCRIPT_DIALOGUE;
    }
    return M_SCRIPT_NONE;
}

// Returns the name that the patches have a jdiff of the script at path
// under, or nullptr: for a file that is no script, without a jdiff, or
// while M_ReadBelow reads.
static const char *M_FindDiffName(
    const M_SOURCE *const source, const char *const path)
{
    if (source->reading_below
        || M_GetScriptKind(source->game, path) == M_SCRIPT_NONE) {
        return nullptr;
    }
    if (Patch_HasDiff(source->stack, path)) {
        return path;
    }
    const char *const name = ThcrapGame_GetFallback(source->game, path);
    if (name != nullptr && Patch_HasDiff(source->stack, name)) {
        return name;
    }
    return nullptr;
}

// Returns the name, from the heap, that the patches have a jdiff under of
// the data file whose TEXT_OVERLAY_SUFFIX overlay path names, or nullptr.
static char *M_FindOverlayDiffName(
    const M_SOURCE *const source, const char *const path)
{
    if (source->reading_below || !Str_EndsWith(path, TEXT_OVERLAY_SUFFIX)) {
        return nullptr;
    }
    const int length = (int)(strlen(path) - strlen(TEXT_OVERLAY_SUFFIX));
    char *const data_path = Str_Format("%.*s", length, path);
    const char *name = data_path;
    if (!Patch_HasDiff(source->stack, name)) {
        name = ThcrapGame_GetFallback(source->game, data_path);
    }
    const bool found = name != nullptr && Patch_HasDiff(source->stack, name);
    char *const diff_name = found ? Str_Dup(name) : nullptr;
    Mem_Free(data_path);
    return diff_name;
}

// Returns the font file that path names below M_FONT_DIR, or nullptr.
static const PATCH_FONT *M_FindFont(
    const M_SOURCE *const source, const char *const path)
{
    const char *const name = VfsNormalize_NameBelow(path, M_FONT_DIR);
    if (name == nullptr) {
        return nullptr;
    }
    for (int32_t i = Patch_GetFontCount(source->stack) - 1; i >= 0; i--) {
        const PATCH_FONT *const font = Patch_GetFont(source->stack, i);
        if (strcmp(font->name, name) == 0) {
            return font;
        }
    }
    return nullptr;
}

// Tells whether path names an ANM file that embeds its images, so that
// the images of the patches lie over them in the file. It does not while
// M_ReadBelow reads.
static bool M_EmbedsImages(const M_SOURCE *const source, const char *const path)
{
    return source->game->embeds_images && !source->reading_below
        && Str_EndsWith(path, ".anm");
}

static bool M_ExistsBelow(M_SOURCE *const source, const char *const path)
{
    source->reading_below = true;
    const bool exists = Vfs_Exists(source->files, path);
    source->reading_below = false;
    return exists;
}

static bool M_HasOverlayDiff(
    const M_SOURCE *const source, const char *const path)
{
    char *const name = M_FindOverlayDiffName(source, path);
    const bool found = name != nullptr;
    Mem_Free(name);
    return found;
}

static bool M_Contains(const VFS_SOURCE *const base, const char *const path)
{
    M_SOURCE *const source = (M_SOURCE *)base;
    return strcmp(path, ENGINE_FILE_PATH) == 0
        || strcmp(path, TRANSLATION_PATH) == 0
        || M_FindName(source, path) != nullptr
        || M_FindDiffName(source, path) != nullptr
        || M_HasOverlayDiff(source, path) || M_FindFont(source, path) != nullptr
        || (M_EmbedsImages(source, path) && M_ExistsBelow(source, path));
}

// Reads the file at path below this source into *data, *size bytes from
// the heap.
static RESULT M_ReadBelow(
    M_SOURCE *const source, const char *const path, uint8_t **const data,
    size_t *const size)
{
    READER reader;
    source->reading_below = true;
    const RESULT opened = Vfs_Open(source->files, path, VFS_IN_MEMORY, &reader);
    source->reading_below = false;
    MUST(opened);
    *size = Reader_Remaining(&reader);
    *data = Reader_ReadAlloc(&reader, *size, &g_HeapAllocator);
    const RESULT read = Reader_Result(&reader);
    Reader_Close(&reader);
    if (!IS_OK(read)) {
        Mem_Free(*data);
        *data = nullptr;
    }
    return read;
}

// Opens out over the bytes that writer, a buffer writer on the heap, holds,
// and closes writer.
static RESULT M_OpenWritten(
    WRITER *const writer, const char *const path, READER *const out)
{
    const RESULT written = Writer_Result(writer);
    if (IS_OK(written)) {
        size_t size = 0;
        uint8_t *const bytes = Writer_TakeBuffer(writer, &size);
        Reader_OpenOwnedBuffer(out, bytes, size, &g_HeapAllocator, path);
    }
    Result_Ignore(Writer_Close(writer));
    return written;
}

// Writes the size bytes of the dialogue file data with diff applied, a
// line that hides the shown translator note starting with
// MSG_REMOVES_NOTE.
static RESULT M_WriteDialogue(
    const THCRAP_GAME *const game, const uint8_t *const data, const size_t size,
    const JSON_VALUE *const diff, WRITER *const writer)
{
    if (game->write_dialogue != nullptr) {
        return game->write_dialogue(data, size, diff, writer);
    }
    const MSG_LIMITS limits = M_GetMsgLimits(game->msg_text_key);
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    MSG_FILE file;
    MUST(Msg_Load(&reader, &limits, &file));
    ThcrapScriptDiff_ApplyMsg(
        file.scripts, file.count, diff, *game->msg_format);
    Msg_Write(&file, &limits, writer);
    Msg_Free(&file);
    return OK;
}

// Writes the size bytes of the ending script data with diff applied.
static RESULT M_WriteEnding(
    const THCRAP_GAME *const game, const uint8_t *const data, const size_t size,
    const JSON_VALUE *const diff, WRITER *const writer)
{
    if (game->write_ending != nullptr) {
        return game->write_ending(data, size, diff, writer);
    }
    size_t patched_size = 0;
    uint8_t *const patched =
        ThcrapScriptDiff_ApplyEnd(data, size, diff, &patched_size);
    Writer_WriteBytes(writer, patched, patched_size);
    Mem_Free(patched);
    return OK;
}

// Opens the script at path below this source with the jdiff of name
// applied.
static RESULT M_OpenScript(
    M_SOURCE *const source, const char *const path, const char *const name,
    READER *const out)
{
    uint8_t *data = nullptr;
    size_t size = 0;
    MUST(M_ReadBelow(source, path, &data, &size));
    ARENA arena;
    Arena_Create(&arena, "thcrap jdiff", M_DIFF_ARENA_CAPACITY);
    const JSON_VALUE *const diff =
        Patch_LoadDiff(source->stack, name, Arena_Allocator(&arena));
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, path);
    RESULT result = OK;
    if (M_GetScriptKind(source->game, path) == M_SCRIPT_DIALOGUE) {
        result = M_WriteDialogue(source->game, data, size, diff, &writer);
    } else {
        result = M_WriteEnding(source->game, data, size, diff, &writer);
    }
    Arena_Free(&arena);
    Mem_Free(data);
    if (!IS_OK(result)) {
        Result_Ignore(Writer_Close(&writer));
        MUST(result, "%s", path);
    }
    return M_OpenWritten(&writer, path, out);
}

// Writes one entry of the overlay: a string member as its text, an array
// of strings as its strings joined with line breaks.
static void M_WriteOverlayEntry(
    WRITER *const writer, const JSON_MEMBER *const member)
{
    const JSON_VALUE *const value = member->value;
    const bool lines = value->type == JSON_ARRAY;
    const int32_t count = lines ? value->array.count : 1;
    for (int32_t i = 0; i < count; i++) {
        const JSON_VALUE *const line = lines ? Json_At(value, i) : value;
        if (line->type != JSON_STRING) {
            LOG_WARNING("jdiff: %s skipped: no string", member->key);
            return;
        }
    }
    Writer_WriteBytes(writer, member->key, strlen(member->key));
    Writer_WriteU8(writer, '\t');
    for (int32_t i = 0; i < count; i++) {
        const JSON_VALUE *const line = lines ? Json_At(value, i) : value;
        if (i > 0) {
            Writer_WriteBytes(writer, "\\n", 2);
        }
        M_WritePlain(writer, Json_GetString(line, ""));
    }
    Writer_WriteU8(writer, '\n');
}

// Opens path, the TEXT_OVERLAY_SUFFIX overlay of a data file, as an entry
// for each member of the data file's jdiff under name.
static RESULT M_OpenOverlay(
    const M_SOURCE *const source, const char *const path,
    const char *const name, READER *const out)
{
    ARENA arena;
    Arena_Create(&arena, "thcrap jdiff", M_DIFF_ARENA_CAPACITY);
    const JSON_VALUE *const diff =
        Patch_LoadDiff(source->stack, name, Arena_Allocator(&arena));
    const bool listed = diff != nullptr && diff->type == JSON_OBJECT;
    const int32_t count = listed ? diff->object.count : 0;
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, path);
    for (int32_t i = 0; i < count; i++) {
        M_WriteOverlayEntry(&writer, &diff->object.members[i]);
    }
    Arena_Free(&arena);
    return M_OpenWritten(&writer, path, out);
}

// Lays the image of reader over the THCRAP_ANM_IMAGE user.
static RESULT M_LayFile(void *const user, READER *const reader)
{
    IMAGE layer;
    MUST(Image_Decode(reader, &g_HeapAllocator, &layer));
    const RESULT result = ThcrapAnmImage_Lay(user, &layer);
    Image_Free(&layer);
    return result;
}

// Lays every patch's image of image's name over image, in the order in
// which the patches apply.
static RESULT M_LayFiles(void *const user, const THCRAP_ANM_IMAGE *const image)
{
    const M_SOURCE *const source = user;
    char *path = nullptr;
    if (!Result_Ignore(
            VfsNormalize_Path(image->name, &g_HeapAllocator, &path))) {
        return OK;
    }
    const char *const name = M_FindName(source, path);
    const RESULT result = name != nullptr
        ? Patch_VisitFiles(source->stack, name, M_LayFile, (void *)image)
        : OK;
    Mem_Free(path);
    return result;
}

// Opens the ANM file at path below this source, which may be a patch's
// own, with the images of the patches laid over the images it embeds. A
// file or an image that fails to load is logged, and the file is served
// with the images laid until then.
static RESULT M_OpenAnm(
    M_SOURCE *const source, const char *const path, READER *const out)
{
    uint8_t *data = nullptr;
    size_t size = 0;
    MUST(M_ReadBelow(source, path, &data, &size));
    const RESULT laid = ThcrapAnmImage_Visit(data, size, M_LayFiles, source);
    Result_Log(Result_Prefix(laid, "%s", path), LOG_LEVEL_WARNING);
    Reader_OpenOwnedBuffer(out, data, size, &g_HeapAllocator, path);
    return OK;
}

static RESULT M_OpenFont(
    const PATCH_FONT *const font, const VFS_MODE mode, READER *const out)
{
    if (mode == VFS_STREAM) {
        return Reader_OpenFile(out, font->path);
    }
    READER file;
    MUST(Reader_OpenFile(&file, font->path));
    const size_t size = Reader_Size(&file);
    void *const data = Reader_ReadAlloc(&file, size, &g_HeapAllocator);
    const RESULT result = Reader_Result(&file);
    Reader_Close(&file);
    MUST(result, "%s", font->path);
    Reader_OpenOwnedBuffer(out, data, size, &g_HeapAllocator, font->path);
    return OK;
}

static RESULT M_Open(
    VFS_SOURCE *const base, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    M_SOURCE *const source = (M_SOURCE *)base;
    if (strcmp(path, ENGINE_FILE_PATH) == 0) {
        Reader_OpenBuffer(out, source->config, source->config_size, path);
        return OK;
    }
    if (strcmp(path, TRANSLATION_PATH) == 0) {
        Reader_OpenBuffer(out, source->texts, source->texts_size, path);
        return OK;
    }
    const char *const diff_name = M_FindDiffName(source, path);
    if (diff_name != nullptr) {
        return M_OpenScript(source, path, diff_name, out);
    }
    char *const overlay_name = M_FindOverlayDiffName(source, path);
    if (overlay_name != nullptr) {
        const RESULT result = M_OpenOverlay(source, path, overlay_name, out);
        Mem_Free(overlay_name);
        return result;
    }
    const PATCH_FONT *const font = M_FindFont(source, path);
    if (font != nullptr) {
        return M_OpenFont(font, mode, out);
    }
    if (M_EmbedsImages(source, path)) {
        return M_OpenAnm(source, path, out);
    }
    const char *const name = M_FindName(source, path);
    FAIL_IF(name == nullptr, "%s is not in the patches", path);
    VFS_SOURCE *const patch_files = source->patch_files;
    return patch_files->funcs->open(patch_files, name, mode, out);
}

static void M_List(
    const VFS_SOURCE *const base, const char *const dir,
    void (*const visit)(void *user, const char *name), void *const user)
{
    const M_SOURCE *const source = (const M_SOURCE *)base;
    source->patch_files->funcs->list(source->patch_files, dir, visit, user);
    if (strcmp(dir, M_FONT_DIR) != 0) {
        return;
    }
    for (int32_t i = 0; i < Patch_GetFontCount(source->stack); i++) {
        const PATCH_FONT *const font = Patch_GetFont(source->stack, i);
        char *const path = Str_Format("%s/%s", M_FONT_DIR, font->name);
        if (M_FindFont(source, path) == font) {
            visit(user, font->name);
        }
        Mem_Free(path);
    }
}

static void M_Close(VFS_SOURCE *const base)
{
    M_SOURCE *const source = (M_SOURCE *)base;
    source->patch_files->funcs->close(source->patch_files);
    Patch_CloseStack(source->stack);
    Allocator_Free(&g_HeapAllocator, source->config, source->config_size);
    Allocator_Free(&g_HeapAllocator, source->texts, source->texts_size);
    Mem_Free(source);
}

static const VFS_SOURCE_FUNCS m_SourceFuncs = {
    .contains = M_Contains,
    .open = M_Open,
    .list = M_List,
    .close = M_Close,
};

// Makes the source of the patches of stack, which it takes, or closes an
// empty stack and leaves *out nullptr.
static void M_CreateSource(
    PATCH_STACK *const stack, const THCRAP_GAME *const game, VFS *const files,
    VFS_SOURCE **const out)
{
    if (Patch_GetCount(stack) == 0) {
        Patch_CloseStack(stack);
        return;
    }
    M_SOURCE *const source = Mem_AllocZ(sizeof(*source));
    source->patch_files = Patch_CreateSource(stack, &g_HeapAllocator);
    source->base.funcs = &m_SourceFuncs;
    source->base.name = source->patch_files->name;
    source->stack = stack;
    source->game = game;
    source->files = files;
    PATCH_STRINGS *const strings = Patch_LoadStrings(stack, M_IMAGE_BASE);
    source->config =
        M_BuildConfig(stack, game, strings, files, &source->config_size);
    source->texts = M_BuildStrings(game, stack, strings, &source->texts_size);
    Patch_FreeStrings(strings);
    *out = &source->base;
}

RESULT Mods_Open(
    const char *const game_id, const FOLDERS *const folders,
    const INI *const settings, VFS *const files, VFS_SOURCE **const out)
{
    *out = nullptr;
    const THCRAP_GAME *const game = ThcrapGame_Find(game_id);
    if (game == nullptr) {
        return OK;
    }
    LOCALE locales[M_MAX_LOCALES];
    PATCH_CHOICE choice = {
        .locales = locales,
        .locale_count = Locale_ListPreferred(locales, M_MAX_LOCALES),
    };
    Patch_ReadChoice(settings, &choice);
    char *dir = nullptr;
    MUST(Patch_GetDir(folders, &dir));
    const PATCH_GAME patch_game = ThcrapGame_GetPatchGame(game);
    PATCH_STACK *stack = nullptr;
    const RESULT opened =
        Patch_OpenStack(dir, game->id, &patch_game, &choice, &stack);
    Mem_Free(dir);
    MUST(opened);
    M_CreateSource(stack, game, files, out);
    return OK;
}

// Returns whether ids, separated by commas, list id.
static bool M_Lists(const char *const ids, const char *const id)
{
    const size_t length = strlen(id);
    for (const char *at = ids; at != nullptr;) {
        const char *const end = at + strcspn(at, ",");
        if ((size_t)(end - at) == length && strncmp(at, id, length) == 0) {
            return true;
        }
        at = *end == ',' ? end + 1 : nullptr;
    }
    return false;
}

// Lists, separated by commas, every installed patch of selection that is
// not a library and not in ids, so that only ids and their dependencies
// can load. Mem_Free releases it.
static char *M_ListOthers(
    const PATCH_SELECTION *const selection, const char *const ids)
{
    char *others = Str_Dup("");
    for (int32_t i = 0; i < Patch_GetEntryCount(selection); i++) {
        const PATCH_ENTRY *const entry = Patch_GetEntry(selection, i);
        if (entry->role == PATCH_ROLE_LIBRARY || M_Lists(ids, entry->id)) {
            continue;
        }
        char *const longer = Str_Format(
            "%s%s%s", others, others[0] != '\0' ? "," : "", entry->id);
        Mem_Free(others);
        others = longer;
    }
    return others;
}

// Fails unless each of ids, separated by commas, is in stack.
static RESULT M_CheckLoaded(
    const PATCH_STACK *const stack, const char *const dir,
    const char *const ids)
{
    for (const char *at = ids; at != nullptr;) {
        const size_t length = strcspn(at, ",");
        bool loaded = false;
        for (int32_t i = 0; i < Patch_GetCount(stack) && !loaded; i++) {
            const char *const id = Patch_Get(stack, i)->id;
            loaded = strlen(id) == length && strncmp(id, at, length) == 0;
        }
        FAIL_IF(!loaded, "%.*s of %s does not load", (int)length, at, dir);
        at = at[length] == ',' ? at + length + 1 : nullptr;
    }
    return OK;
}

RESULT Mods_OpenStack(
    const char *const game_id, const char *const dir, const char *const ids,
    VFS *const files, VFS_SOURCE **const out)
{
    *out = nullptr;
    const THCRAP_GAME *const game = ThcrapGame_Find(game_id);
    FAIL_IF(game == nullptr, "%s takes no mods", game_id);
    PATCH_SELECTION *selection = nullptr;
    MUST(Patch_Select(dir, game->id, nullptr, &selection));
    char *const others = M_ListOthers(selection, ids);
    Patch_FreeSelection(selection);
    const PATCH_CHOICE choice = { .enabled = true, .disabled = others };
    const PATCH_GAME patch_game = ThcrapGame_GetPatchGame(game);
    PATCH_STACK *stack = nullptr;
    const RESULT opened =
        Patch_OpenStack(dir, game->id, &patch_game, &choice, &stack);
    Mem_Free(others);
    MUST(opened);
    const RESULT loaded = M_CheckLoaded(stack, dir, ids);
    if (!IS_OK(loaded)) {
        Patch_CloseStack(stack);
        return loaded;
    }
    M_CreateSource(stack, game, files, out);
    return OK;
}

RESULT Mods_GetDir(const FOLDERS *const folders, char **const out)
{
    return Patch_GetDir(folders, out);
}
