#include "th02/assets/translator/dialogue.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/io/reader.h"

#include <stdio.h>
#include <string.h>

// The lines of a box, and the bytes of a line that the box shows.
#define M_LINES 2
#define M_LINE_BYTES 36

// Holds the lines of a box while it is edited, with room for the lines
// that inserts add past its two. Only two are kept in the end.
#define M_ROOM 16

typedef struct {
    const TRANSLATION_FILE *file;
    const TEXT_FONT *font;
    const ALLOCATOR *allocator;
    DIALOGUE_ASSETS *dialogue;
} M_EDIT;

typedef struct {
    FONTS_TRAM_TEXT lines[M_ROOM];
    int32_t count;
} M_BOX_LINES;

// Says whether key names a line of one of the boxes of the dialogue at
// structure.
static bool M_HasLine(const void *const structure, const char *const key)
{
    const DIALOGUE_ASSETS *const dialogue = structure;
    int32_t numbers[2];
    return Translation_ParseKey(key, 2, numbers) && numbers[0] < dialogue->count
        && numbers[1] < M_LINES;
}

// Returns how many of the first size bytes of CP932 text end on a whole
// character.
static size_t M_Fit(const char *const bytes, const size_t size)
{
    size_t offset = 0;
    while (offset < size) {
        const uint8_t lead = (uint8_t)bytes[offset];
        const bool wide = (lead >= 0x81 && lead <= 0x9f) || lead >= 0xe0;
        const size_t length = wide ? 2 : 1;
        if (offset + length > size) {
            break;
        }
        offset += length;
    }
    return offset;
}

static RESULT M_AddText(
    const M_EDIT *const edit, M_BOX_LINES *const out, const char *const text,
    const TRANSLATION_EDIT *const source)
{
    if (out->count == M_ROOM) {
        TranslationEdit_Warn(source, "too many lines");
        return OK;
    }
    char *const bytes = FontAssets_EncodeText(edit->font, text);
    size_t size = strlen(bytes);
    if (size > M_LINE_BYTES) {
        TranslationEdit_Warn(source, "text past the box's 36 bytes is cut");
        size = M_Fit(bytes, M_LINE_BYTES);
    }
    READER reader;
    Reader_OpenBuffer(&reader, (const uint8_t *)bytes, size, nullptr);
    FONTS_TRAM_TEXT *const line = &out->lines[out->count++];
    const RESULT result = FontAssets_ReadTramText(
        &reader, size, edit->font, edit->allocator, line);
    Reader_Close(&reader);
    Mem_Free(bytes);
    return result;
}

// Adds each text command of commands, source's block, as a line.
static RESULT M_AddBlock(
    const M_EDIT *const edit, M_BOX_LINES *const out,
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
    const M_EDIT *const edit, M_BOX_LINES *const out, const char *const key,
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

// Edits the lines of box, keyed "<box>.<line>", as edit's file says.
static RESULT M_EditBox(const M_EDIT *const edit, const uint8_t box)
{
    DIALOGUE_BOX *const lines = &edit->dialogue->boxes[box];
    M_BOX_LINES edited = {};
    for (int32_t i = 0; i < M_LINES; i++) {
        char key[16];
        snprintf(key, sizeof(key), "%d.%d", box, i);
        MUST(M_AddInserts(edit, &edited, key, TRANSLATION_EDIT_INSERT_BEFORE));
        const TRANSLATION_EDIT *const line =
            TranslationFile_FindEdit(edit->file, key);
        if (line == nullptr) {
            if (edited.count < M_ROOM) {
                edited.lines[edited.count++] = lines->lines[i];
            }
        } else if (line->kind == TRANSLATION_EDIT_REPLACE) {
            MUST(M_AddText(edit, &edited, line->replace.text, line));
            MUST(M_AddBlock(edit, &edited, &line->replace.commands, line));
        }
        MUST(M_AddInserts(edit, &edited, key, TRANSLATION_EDIT_INSERT_AFTER));
    }
    if (edited.count > M_LINES) {
        LOG_WARNING(
            "%s: box %d keeps its first %d lines of %d", edit->file->path, box,
            M_LINES, edited.count);
    }
    for (int32_t i = 0; i < M_LINES; i++) {
        lines->lines[i] = (FONTS_TRAM_TEXT) {};
        if (i < edited.count) {
            lines->lines[i] = edited.lines[i];
        }
    }
    return OK;
}

RESULT TranslatorDialogue_Apply(
    const TRANSLATION *const translation, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, const uint8_t stage,
    DIALOGUE_ASSETS *const dialogue)
{
    char path[16];
    snprintf(path, sizeof(path), "stage%d.txt", stage);
    const M_EDIT edit = {
        .file = Translation_FindFile(translation, path),
        .font = font,
        .allocator = allocator,
        .dialogue = dialogue,
    };
    if (edit.file == nullptr) {
        return OK;
    }
    TranslationFile_WarnUnknown(edit.file, dialogue, M_HasLine);
    for (uint8_t box = 0; box < dialogue->count; box++) {
        MUST(M_EditBox(&edit, box));
    }
    return OK;
}
