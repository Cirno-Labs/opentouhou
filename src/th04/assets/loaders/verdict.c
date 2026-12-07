#include "th04/assets/loaders/verdict.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/display/draw.h"
#include "th04/display/palette.h"
#include "th04/display/video.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "pc98/zun/random.h"

#include <string.h>

static const char *const m_Text[VERDICT_TEXT_COUNT] = {
    "　　　　　　　 腕前判定",
    "難易度",
    "最終得点",
    "ミス回数",
    "ボム使用回数",
    "ゲーム達成率",
    "悪霊退治率",
    "アイテム回収率",
    "得点アイテム最高点率",
    "気合い",
    "処理落ち率",
    "あなたの腕前",
    "回",
    "点",
    "．",
    "％",
    "？？？？？？点",
    "処理落ちによる判定不可",
};

static RESULT M_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, VERDICT_ASSETS *const out)
{
    VERDICT_DATA *const data = Allocator_AllocZ(allocator, sizeof(*data));
    out->data = data;
    MUST(Pictures_Load(files, "op/UDE.PI", allocator, &data->picture));
    FAIL_IF(
        data->picture.width != VIDEO_WIDTH
            || data->picture.height != VIDEO_HEIGHT,
        "Verdict picture must be 640 by 400");
    for (size_t i = 0; i < VERDICT_TEXT_COUNT; i++) {
        MUST(Fonts_LoadText(font, m_Text[i], allocator, &data->text[i]));
    }
    READER reader;
    MUST(Vfs_Open(files, "op/_UDE.TXT", VFS_STREAM, &reader));
    uint8_t records[26][30];
    Reader_ReadBytes(&reader, records, sizeof(records));
    const RESULT status = Reader_Result(&reader);
    Reader_Close(&reader);
    MUST(status);
    for (size_t i = 0; i < 26; i++) {
        records[i][28] = 0;
        size_t length = 0;
        while (records[i][length] != 0) {
            length++;
        }
        char *text;
        MUST(Cp932_Decode((const char *)records[i], length, &text));
        const RESULT result =
            Fonts_LoadText(font, text, allocator, &data->commentary[i]);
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
    const RESULT result = M_Load(files, font, allocator, out);
    if (!IS_OK(result)) {
        VerdictAssets_Free(out, allocator);
    }
    return result;
}

void VerdictAssets_Free(
    VERDICT_ASSETS *const assets, const ALLOCATOR *const allocator)
{
    VERDICT_DATA *const data = (VERDICT_DATA *)assets->data;
    if (data != nullptr) {
        Pictures_Free(&data->picture, allocator);
        for (size_t i = 0; i < VERDICT_TEXT_COUNT; i++) {
            Fonts_FreeText(&data->text[i], allocator);
        }
        for (size_t i = 0; i < 26; i++) {
            Fonts_FreeText(&data->commentary[i], allocator);
        }
        Allocator_Free(allocator, data, sizeof(*data));
    }
    memset(assets, 0, sizeof(*assets));
}
