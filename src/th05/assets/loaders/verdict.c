#include "th05/assets/loaders/verdict.h"

#include "th05/display/video.h"
#include "th05/strings.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "core/text/text_overlay.h"
#include "pc98/zun/pi.h"

#include <stdio.h>
#include <string.h>

#define M_COMMENTARY_PATH "op/_UDE.TXT"
#define M_KEY_SIZE 32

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

// Loads commentary record i from its record bytes, or from the overlay
// text of op/_UDE.TXT keyed "<record>", from 0.
static RESULT M_Commentary(
    const TEXT_FONT *const font, const TEXT_OVERLAY *const overlay,
    const size_t i, uint8_t *const record, const ALLOCATOR *const allocator,
    VERDICT_DATA *const data)
{
    char key[M_KEY_SIZE];
    snprintf(key, sizeof(key), "%zu", i);
    const char *const override = TextOverlay_Find(overlay, key);
    if (override != nullptr) {
        return FontAssets_LoadText(
            font, override, allocator, &data->commentary[i]);
    }
    record[28] = 0;
    size_t length = 0;
    while (record[length] != 0) {
        length++;
    }
    char *text;
    MUST(Cp932_Decode((const char *)record, length, &text));
    const RESULT result =
        FontAssets_LoadText(font, text, allocator, &data->commentary[i]);
    Mem_Free(text);
    return result;
}

static RESULT M_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, VERDICT_ASSETS *const out)
{
    VERDICT_DATA *const data = Allocator_AllocZ(allocator, sizeof(*data));
    out->data = data;
    MUST(Pi_LoadFile(files, "op/UDE.PI", allocator, &data->picture));
    FAIL_IF(
        data->picture.width != VIDEO_WIDTH
            || data->picture.height != VIDEO_HEIGHT,
        "Verdict picture must be 640 by 400");
    for (size_t i = 0; i < VERDICT_TEXT_COUNT; i++) {
        MUST(FontAssets_LoadText(
            font, g_Strings[m_Text[i]], allocator, &data->text[i]));
    }
    READER reader;
    MUST(Vfs_Open(files, M_COMMENTARY_PATH, VFS_STREAM, &reader));
    uint8_t records[VERDICT_COMMENTS][30];
    Reader_ReadBytes(&reader, records, sizeof(records));
    const RESULT status = Reader_Result(&reader);
    Reader_Close(&reader);
    MUST(status);
    TEXT_OVERLAY *overlay = nullptr;
    MUST(
        TextOverlay_Load(files, M_COMMENTARY_PATH, &g_HeapAllocator, &overlay));
    RESULT result = OK;
    for (size_t i = 0; IS_OK(result) && i < VERDICT_COMMENTS; i++) {
        result = M_Commentary(font, overlay, i, records[i], allocator, data);
    }
    TextOverlay_Free(overlay);
    return result;
}

RESULT VerdictAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, VERDICT_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return M_Load(files, font, allocator, out);
}
