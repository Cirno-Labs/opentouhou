#include "th05/assets/loaders/verdict.h"

#include "th05/display/video.h"
#include "th05/strings.h"

#include "core/base/assert.h"
#include "core/text/font_rom.h"
#include "pc98/translator/pi.h"
#include "pc98/zun/pi.h"

#include <string.h>

static const STRING m_Text[VERDICT_TEXT_COUNT] = {
    STRING_VERDICT_TITLE,         STRING_VERDICT_RANK,
    STRING_VERDICT_SCORE,         STRING_VERDICT_MISSES,
    STRING_VERDICT_BOMBS,         STRING_VERDICT_COMPLETION,
    STRING_VERDICT_ENEMIES,       STRING_VERDICT_ITEMS,
    STRING_VERDICT_POINTS,        STRING_VERDICT_GUTS,
    STRING_VERDICT_SLOW,          STRING_VERDICT_SKILL,
    STRING_VERDICT_TIMES,         STRING_VERDICT_POINT,
    STRING_VERDICT_DOT,           STRING_VERDICT_PERCENT,
    STRING_VERDICT_UNKNOWN_SCORE, STRING_VERDICT_UNKNOWN_SKILL,
    STRING_VERDICT_STAGE_1,       STRING_VERDICT_STAGE_2,
    STRING_VERDICT_STAGE_3,       STRING_VERDICT_STAGE_4,
    STRING_VERDICT_STAGE_5,       STRING_VERDICT_STAGE_6,
    STRING_VERDICT_FINAL_SCORE,
};

static RESULT M_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, VERDICT_ASSETS *const out)
{
    VERDICT_DATA *const data = Allocator_AllocZ(allocator, sizeof(*data));
    out->data = data;
    MUST(Pi_LoadFile(files, "op/UDE.PI", allocator, &data->picture));
    TranslatorPi_Edits("op/UDE.PI", &data->picture);
    FAIL_IF(
        data->picture.width != VIDEO_WIDTH
            || data->picture.height != VIDEO_HEIGHT,
        "Verdict picture must be 640 by 400");
    for (size_t i = 0; i < VERDICT_TEXT_COUNT; i++) {
        MUST(FontAssets_LoadText(
            font, g_Strings[m_Text[i]], allocator, &data->text[i]));
    }
    READER reader;
    MUST(Vfs_Open(files, "op/_UDE.TXT", VFS_STREAM, &reader));
    uint8_t records[VERDICT_COMMENTS][30];
    Reader_ReadBytes(&reader, records, sizeof(records));
    const RESULT status = Reader_Result(&reader);
    Reader_Close(&reader);
    MUST(status);
    for (size_t i = 0; i < VERDICT_COMMENTS; i++) {
        records[i][28] = 0;
        size_t length = 0;
        while (records[i][length] != 0) {
            length++;
        }
        char *text;
        MUST(FontRom_Decode((const char *)records[i], length, &text));
        const RESULT result =
            FontAssets_LoadText(font, text, allocator, &data->commentary[i]);
        Mem_Free(text);
        MUST(result);
    }
    return OK;
}

RESULT VerdictAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, VERDICT_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return M_Load(files, font, allocator, out);
}
