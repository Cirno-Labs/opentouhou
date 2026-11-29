#include "th02/assets/scripts.h"

#include "th02/display/text.h"
#include "th02/session.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"

#include <string.h>

// MAIN.EXE's five pause labels (DGROUP), Shift-JIS, in PAUSE_DRAW_KIND
// order (Resume, Quit, Prompt, No, Yes).
static const char m_Resume[] = "ゲーム再開";
static const char m_Quit[] = "ゲーム終了";
static const char m_Prompt[] =
    "ほんとに終了しちゃ"
    "うの";
static const char m_No[] =
    "うそです。すみませ"
    "ん。";
static const char m_Yes[] =
    "　　はい、やめます"
    "。　";

static RESULT M_Text(
    const char *const text, const ALLOCATOR *const allocator,
    TEXT_STRING *const out)
{
    char *bytes;
    MUST(Cp932_Encode(text, strlen(text), &bytes));
    const size_t size = strlen(bytes);
    READER reader;
    Reader_OpenBuffer(&reader, (const uint8_t *)bytes, size, nullptr);
    const RESULT result = Text_ReadString(&reader, size, allocator, out);
    Reader_Close(&reader);
    Mem_Free(bytes);
    return result;
}

static RESULT M_LoadPause(PAUSE_ASSETS *const assets)
{
    MUST(M_Text(m_Resume, &assets->allocator, &assets->labels[0]));
    MUST(M_Text(m_Quit, &assets->allocator, &assets->labels[1]));
    MUST(M_Text(m_Prompt, &assets->allocator, &assets->labels[2]));
    MUST(M_Text(m_No, &assets->allocator, &assets->labels[3]));
    MUST(M_Text(m_Yes, &assets->allocator, &assets->labels[4]));
    return OK;
}

RESULT Scripts_LoadPauseLabels(
    const ALLOCATOR *const allocator, PAUSE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    out->allocator = *allocator;
    const RESULT result = M_LoadPause(out);
    if (!IS_OK(result)) {
        Scripts_FreePauseLabels(out);
    }
    return result;
}

void Scripts_FreePauseLabels(PAUSE_ASSETS *const assets)
{
    for (size_t i = 0; i < ARRAY_SIZE(assets->labels); i++) {
        const TEXT_STRING *const text = &assets->labels[i];
        if (text->text != nullptr) {
            Allocator_Free(
                &assets->allocator, (void *)text->text, strlen(text->text) + 1);
        }
        Allocator_Free(
            &assets->allocator, (void *)text->characters,
            (size_t)text->count * sizeof(*text->characters));
    }
    memset(assets, 0, sizeof(*assets));
}

static TEXT_STRING *M_Field(BONUS_ASSETS *const assets, const size_t index)
{
    if (index < ARRAY_SIZE(assets->labels)) {
        return &assets->labels[index];
    }
    return index == 10 ? &assets->point
        : index == 11  ? &assets->times
                       : &assets->equals;
}

// MAIN.EXE's 13 bonus/Extra labels (DGROUP), Shift-JIS.
static const char *const m_Labels[] = {
    " 難易度",    "ステージ", "ボム",     "ミス",     "靈撃初期数",
    "靈夢初期数", "クリア",   "ミス回数", "ボム回数", "クリアタイム",
};

static const char m_Point[] = "点";
static const char m_Times[] = "×";
static const char m_Equals[] = "＝";

static RESULT M_LoadBonus(BONUS_ASSETS *const assets)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Labels); i++) {
        MUST(M_Text(m_Labels[i], &assets->allocator, M_Field(assets, i)));
    }
    MUST(M_Text(m_Point, &assets->allocator, &assets->point));
    MUST(M_Text(m_Times, &assets->allocator, &assets->times));
    MUST(M_Text(m_Equals, &assets->allocator, &assets->equals));
    return OK;
}

RESULT Scripts_LoadBonusLabels(
    const ALLOCATOR *const allocator, BONUS_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    out->allocator = *allocator;
    const RESULT result = M_LoadBonus(out);
    if (!IS_OK(result)) {
        Scripts_FreeBonusLabels(out);
    }
    return result;
}

void Scripts_FreeBonusLabels(BONUS_ASSETS *const assets)
{
    for (size_t i = 0; i < 13; i++) {
        const TEXT_STRING *const text = M_Field(assets, i);
        if (text->text != nullptr) {
            Allocator_Free(
                &assets->allocator, (void *)text->text, strlen(text->text) + 1);
        }
        Allocator_Free(
            &assets->allocator, (void *)text->characters,
            (size_t)text->count * sizeof(*text->characters));
    }
    memset(assets, 0, sizeof(*assets));
}

static RESULT M_Boxes(READER *const reader, DIALOGUE_ASSETS *const out)
{
    const size_t size = Reader_Remaining(reader);
    FAIL_IF(size % 80 != 0 || size > 64 * 80, "Invalid dialogue text length");
    out->count = (uint8_t)(size / 80);
    if (out->count != 0) {
        out->boxes =
            Allocator_AllocZ(&out->allocator, out->count * sizeof(*out->boxes));
    }
    for (uint8_t box = 0; box < out->count; box++) {
        for (size_t line = 0; line < 2; line++) {
            MUST(Text_ReadString(
                reader, 36, &out->allocator, &out->boxes[box].lines[line]));
            Reader_Skip(reader, 4);
        }
    }
    return Reader_Result(reader);
}

static RESULT M_LoadDialogue(
    VFS *const files, DIALOGUE_ASSETS *const out, const uint8_t stage)
{
    char path[] = "stage0.txt";
    path[5] += stage;
    READER reader;
    MUST(Vfs_Open(files, path, VFS_IN_MEMORY, &reader));
    const RESULT boxes = M_Boxes(&reader, out);
    Reader_Close(&reader);
    MUST(boxes);
    uint8_t blank[36];
    for (size_t i = 0; i < sizeof(blank); i += 2) {
        blank[i] = 0x81;
        blank[i + 1] = 0x40;
    }
    Reader_OpenBuffer(&reader, blank, sizeof(blank), nullptr);
    const RESULT text =
        Text_ReadString(&reader, sizeof(blank), &out->allocator, &out->blank);
    Reader_Close(&reader);
    MUST(text);
    MUST(Vfs_Open(files, "miko_k.mpn", VFS_IN_MEMORY, &reader));
    const RESULT faces = Tiles_LoadSheet(&reader, &out->allocator, &out->faces);
    Reader_Close(&reader);
    MUST(faces);
    FAIL_IF(out->faces.count < 191, "Missing dialogue portrait tiles");
    return OK;
}

static void M_FreeText(
    const ALLOCATOR *const allocator, const TEXT_STRING *const text)
{
    if (text->text != nullptr) {
        Allocator_Free(allocator, (void *)text->text, strlen(text->text) + 1);
    }
    Allocator_Free(
        allocator, (void *)text->characters,
        (size_t)text->count * sizeof(*text->characters));
}

RESULT Scripts_LoadDialogue(
    VFS *const files, const uint8_t stage, const ALLOCATOR *const allocator,
    DIALOGUE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(stage >= SESSION_STAGE_COUNT, "Invalid dialogue stage");
    out->allocator = *allocator;
    const RESULT result = M_LoadDialogue(files, out, stage);
    if (!IS_OK(result)) {
        Scripts_FreeDialogue(out);
    }
    return result;
}

void Scripts_FreeDialogue(DIALOGUE_ASSETS *const assets)
{
    for (uint8_t box = 0; box < assets->count; box++) {
        for (size_t line = 0; line < 2; line++) {
            M_FreeText(&assets->allocator, &assets->boxes[box].lines[line]);
        }
    }
    Allocator_Free(
        &assets->allocator, assets->boxes,
        assets->count * sizeof(*assets->boxes));
    M_FreeText(&assets->allocator, &assets->blank);
    Allocator_Free(
        &assets->allocator, assets->faces.pixels,
        (size_t)assets->faces.count * 256);
    memset(assets, 0, sizeof(*assets));
}

// MAIN.EXE's dialogue tables (DGROUP), baked in verbatim: box counts and
// per-script portrait IDs (0x1150), then the stage-specific face lists
// (0x1264-0x12d5) that aren't indexed by the generic counts/faces table.
// stage4_before/after/no_continue store 16-bit portrait IDs in the exe;
// every value is <256, so they're kept as bytes like the others.
static const uint8_t m_Counts[12] = { 16, 8, 22, 11, 8, 3, 16, 4, 0, 0, 22, 6 };
static const uint8_t m_Faces[12][22] = {
    { 0, 96, 51, 96, 9, 96, 0, 96, 99, 99, 48, 12, 99, 99, 6, 99 },
    { 99, 99, 57, 96, 3, 99, 9, 96 },
    { 102, 102, 57, 60,  102, 102, 60,  9, 150, 54, 102,
      102, 96,  54, 102, 60,  9,   102, 9, 150, 57, 150 },
    { 9, 54, 57, 9, 96, 150, 57, 96, 54, 96, 12 },
    { 6, 96, 96, 12, 96, 51, 96 },
    { 12, 96, 12 },
    { 105, 6, 96, 12, 6, 6, 105, 105, 12, 96, 6, 6, 105, 105, 105, 105 },
    { 147, 0, 96 },
    { 0 },
    { 0 },
    { 153, 0,   153, 3,   153, 6,  153, 153, 153, 57, 153,
      57,  153, 57,  153, 153, 57, 153, 12,  96,  12, 153 },
    { 9, 156, 9, 96, 96, 12 },
};

static const uint8_t m_Stage4Intro[8] = { 57, 96, 96, 57, 96, 57, 96, 57 };
static const uint8_t m_Stage4Marisa[11] = { 57, 144, 6,  144, 144, 144,
                                            6,  144, 96, 0,   96 };
static const uint8_t m_Stage4Before[3] = { 96, 54, 144 };
static const uint8_t m_Stage4After[5] = { 144, 12, 96, 57, 144 };
static const uint8_t m_Stage4NoContinue[5] = { 96, 96, 57, 96, 57 };
static const uint8_t m_Stage5Continued[22] = {
    105, 57, 105, 6,  6,   105, 105, 6, 105, 6,   6,
    96,  6,  105, 57, 105, 0,   96,  6, 6,   105, 105,
};

static const uint8_t m_Stage5NoContinue[17] = {
    105, 0, 105, 6, 105, 105, 105, 105, 105, 6, 105, 105, 105, 6, 6, 105, 105,
};

static const uint8_t m_Stage5FormContinued[5] = { 105, 105, 6, 105, 57 };
static const uint8_t m_Stage5FormNoContinue[4] = { 108, 6, 108, 12 };

// The 10 Shift-JIS full-width digit glyphs MAIN.EXE's numeral selector
// pointer table (0x1278) leads to (offsets 0x1306-0x1322), 2 bytes each.
static const uint8_t m_DigitCodes[10][2] = {
    { 0x82, 0x4f }, { 0x82, 0x50 }, { 0x82, 0x51 }, { 0x82, 0x52 },
    { 0x82, 0x53 }, { 0x82, 0x54 }, { 0x82, 0x55 }, { 0x82, 0x56 },
    { 0x82, 0x57 }, { 0x82, 0x58 },
};

static RESULT M_Digit(const uint8_t *const bytes, TEXT_CHARACTER *const digit)
{
    READER reader;
    Reader_OpenBuffer(&reader, bytes, 2, nullptr);
    TEXT_STRING text;
    const RESULT result = Text_ReadString(&reader, 2, &g_HeapAllocator, &text);
    Reader_Close(&reader);
    MUST(result);
    const bool valid = text.count == 1 && text.characters[0].wide;
    if (valid) {
        *digit = text.characters[0];
    }
    Allocator_Free(&g_HeapAllocator, (void *)text.text, strlen(text.text) + 1);
    Allocator_Free(
        &g_HeapAllocator, (void *)text.characters,
        (size_t)text.count * sizeof(*text.characters));
    FAIL_IF(!valid, "Invalid dialogue numeral");
    return OK;
}

static RESULT M_LoadScripts(DIALOGUE_SCRIPTS *const out)
{
    memcpy(out->counts, m_Counts, sizeof(out->counts));
    memcpy(out->faces, m_Faces, sizeof(out->faces));
    memcpy(out->stage4_intro, m_Stage4Intro, sizeof(out->stage4_intro));
    memcpy(out->stage4_marisa, m_Stage4Marisa, sizeof(out->stage4_marisa));
    memcpy(out->stage4_before, m_Stage4Before, sizeof(out->stage4_before));
    memcpy(out->stage4_after, m_Stage4After, sizeof(out->stage4_after));
    memcpy(
        out->stage4_no_continue, m_Stage4NoContinue,
        sizeof(out->stage4_no_continue));
    memcpy(
        out->stage5_continued, m_Stage5Continued,
        sizeof(out->stage5_continued));
    memcpy(
        out->stage5_no_continue, m_Stage5NoContinue,
        sizeof(out->stage5_no_continue));
    memcpy(
        out->stage5_form_continued, m_Stage5FormContinued,
        sizeof(out->stage5_form_continued));
    memcpy(
        out->stage5_form_no_continue, m_Stage5FormNoContinue,
        sizeof(out->stage5_form_no_continue));
    for (size_t i = 0; i < ARRAY_SIZE(out->counts); i++) {
        FAIL_IF(out->counts[i] > 22, "Invalid dialogue box count");
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_DigitCodes); i++) {
        MUST(M_Digit(m_DigitCodes[i], &out->digits[i]));
    }
    return OK;
}

RESULT Scripts_LoadDialogueScripts(DIALOGUE_SCRIPTS *const out)
{
    memset(out, 0, sizeof(*out));
    const RESULT result = M_LoadScripts(out);
    if (!IS_OK(result)) {
        memset(out, 0, sizeof(*out));
    }
    return result;
}

RESULT Scripts_LoadEndingStory(
    READER *const reader, const FONTS_GLYPH_LOADER *const font,
    const ALLOCATOR *const allocator, ENDING_TEXT_SCRIPT *const out)
{
    *out = (ENDING_TEXT_SCRIPT) {};
    MUST(Reader_Result(reader));
    const size_t size = Reader_Remaining(reader);
    FAIL_IF(
        size == 0 || size % 46 != 0 || size / 46 > 100,
        "Invalid ending text record count");
    const size_t count = size / 46;
    FONTS_TEXT *const lines =
        Allocator_AllocZ(allocator, count * sizeof(*lines));
    for (size_t i = 0; i < count; i++) {
        READER field = Reader_Slice(reader, 46);
        const RESULT result = Fonts_ReadGlyphs(
            &field, ENDING_TEXT_LINE_BYTES, font, allocator, &lines[i]);
        Reader_Close(&field);
        MUST(result);
    }
    *out = (ENDING_TEXT_SCRIPT) { lines, (uint16_t)count };
    return OK;
}

RESULT Scripts_LoadEndingVerdict(
    READER *const story, READER *const titles,
    const FONTS_GLYPH_LOADER *const font, const ALLOCATOR *const allocator,
    ENDING_TEXT_SCRIPT *const out)
{
    *out = (ENDING_TEXT_SCRIPT) {};
    MUST(Reader_Result(story));
    MUST(Reader_Result(titles));
    const size_t size = Reader_Remaining(story);
    FAIL_IF(
        size <= 12 * 46 || size > 100 * 46 || size % 46 != 0
            || Reader_Remaining(titles) != 12 * 46,
        "Invalid verdict text extent");
    uint8_t *const bytes = Mem_AllocZ(size + 1);
    Reader_ReadBytes(story, bytes, size);
    Reader_ReadBytes(titles, bytes, 12 * 46);
    RESULT result = Reader_Result(story);
    if (IS_OK(result)) {
        result = Reader_Result(titles);
    }
    FONTS_TEXT *const lines = Allocator_AllocZ(allocator, 12 * sizeof(*lines));
    for (size_t i = 0; i < 12 && IS_OK(result); i++) {
        READER string;
        Reader_OpenBuffer(&string, bytes + i * 46, size + 1 - i * 46, nullptr);
        result = Fonts_ReadGlyphs(
            &string, Reader_Remaining(&string), font, allocator, &lines[i]);
        Reader_Close(&string);
    }
    Mem_Free(bytes);
    MUST(result);
    *out = (ENDING_TEXT_SCRIPT) { lines, 12 };
    return OK;
}

// MAINE.EXE's twenty credits/version/verdict labels (DGROUP), Shift-JIS, in
// ENDING_LABEL order.
static const char *const m_EndingLabels[ENDING_LABEL_COUNT] = {
    "ver 1.00",
    ("封魔録　　ＳＴＡ"
     "ＦＦ"),
    ("プログラム　　　"
     "ＺＵＮ"),
    ("グラフィック　Ｚ"
     "ＵＮ"),
    ("　　　　　　　高"
     "附日向"),
    ("　　　　（オール"
     "クリア画）"),
    ("ＭＵＳＩＣ　　Ｚ"
     "ＵＮ"),
    ("ＴＥＳＴ　ＰＬＡ"
     "ＹＥＲ"),
    "　　　　かおる",
    "　　　　Ｃ－Ｗ",
    "　　 山田　恵一郎",
    (" その他大勢のみな"
     "さん"),
    ("Ｔｈａｎｋ　ｙｏ"
     "ｕ　ｆｏｒ　ｐｌ"
     "ａｙｉｎｇ"),
    "　最終得点",
    "コンティニュー",
    "　 ランク",
    "プレイヤー初期",
    " 霊撃初期数",
    "あなたの腕前",
    ("１９９７　ＺＵＮ  (Amus"
     "ement Makers)"),
};

// The ending program's four gaiji rank labels (DGROUP+0x90).
static const char *const m_EndingRanks[] = {
    "  EASY ",
    " NORMAL",
    "  HARD ",
    "LUNATIC",
};

static RESULT M_Graphics(
    const char *const text, const FONTS_GLYPH_LOADER *const font,
    const ALLOCATOR *const allocator, FONTS_TEXT *const out)
{
    char *bytes;
    MUST(Cp932_Encode(text, strlen(text), &bytes));
    const size_t size = strlen(bytes);
    READER reader;
    Reader_OpenBuffer(&reader, (const uint8_t *)bytes, size, nullptr);
    const RESULT result = Fonts_ReadGlyphs(&reader, size, font, allocator, out);
    Reader_Close(&reader);
    Mem_Free(bytes);
    return result;
}

RESULT Scripts_LoadEndingLabels(
    const FONTS_GLYPH_LOADER *const font, const ALLOCATOR *const allocator,
    ENDING_LABELS *const out)
{
    memset(out, 0, sizeof(*out));
    ENDING_LABELS labels = {};
    for (size_t i = 0; i < ENDING_LABEL_COUNT; i++) {
        MUST(M_Graphics(m_EndingLabels[i], font, allocator, &labels.text[i]));
    }
    for (size_t i = 0; i < ARRAY_SIZE(labels.ranks); i++) {
        const TEXT_GAIJI rank = Text_ToGaiji(m_EndingRanks[i]);
        memcpy(labels.ranks[i], rank.glyphs, sizeof(labels.ranks[i]));
    }
    *out = labels;
    return OK;
}

static const char m_StageLabel[] = "STAGE1";
static const char m_ExtraLabel[] = "EXTRA  STAGE";
static const char m_DemoLabel[] = "DEMO PLAY";

// The six stage titles and twelve music titles, Shift-JIS, pointed to by
// MAIN.EXE's two offset tables (0xc8, 0xb0); baked in by content instead.
static const char *const m_Stages[6] = {
    "紫野　～ Purple Dawn",
    "雷獣　～Midnight Rainstorm",
    "紅夢　～ Scarlet Dream",
    "霊魔　～Revengeful Ghost",
    ("封魔　～東方封魔"
     "録 and ..."),
    ("異空　～"
     "for Lunatic Gamers"),
};

static const char *const m_Music[12] = {
    ("　 博麗　～"
     "Eastern Wind "),
    "　  She's in a temper!! ",
    "　   End of Daylight　  ",
    ("   　 やみのちから　"
     "　  "),
    ("　　　　　幻夢界"
     "　　　　"),
    (" 　　　死を賭して"
     "　　　 "),
    ("ひもろぎ、むらさ"
     "きにもえ"),
    "   　 恋色マジック 　   ",
    ("　東方封魔録　～"
     "幽幻乱舞"),
    "   Complete Darkness    ",
    "   　 エキストララブ    ",
    ("  戦車むすめのみる"
     "ゆめ  "),
};

static const char m_Blank[] =
    "                                                ";
static const char m_MusicBlank[] = "                          ";

static TEXT_STRING *M_TitleField(
    STAGE_TITLE_ASSETS *const assets, const size_t index)
{
    return index < 6  ? &assets->stages[index]
        : index < 18  ? &assets->music[index - 6]
        : index == 18 ? &assets->blank
                      : &assets->music_blank;
}

// The byte length of text once CP932-encoded, for the stage title
// half-width count.
static RESULT M_EncodedSize(const char *const text, size_t *const out)
{
    char *bytes;
    MUST(Cp932_Encode(text, strlen(text), &bytes));
    *out = strlen(bytes);
    Mem_Free(bytes);
    return OK;
}

static RESULT M_LoadTitles(STAGE_TITLE_ASSETS *const assets)
{
    const TEXT_GAIJI stage = Text_ToGaiji(m_StageLabel);
    const TEXT_GAIJI extra = Text_ToGaiji(m_ExtraLabel);
    const TEXT_GAIJI demo = Text_ToGaiji(m_DemoLabel);
    memcpy(assets->stage_label, stage.glyphs, sizeof(assets->stage_label));
    memcpy(assets->extra_label, extra.glyphs, sizeof(assets->extra_label));
    memcpy(assets->demo_label, demo.glyphs, sizeof(assets->demo_label));
    for (size_t i = 0; i < 6; i++) {
        size_t size;
        MUST(M_EncodedSize(m_Stages[i], &size));
        assets->halfwidths[i] = (uint8_t)(size / 2);
        MUST(M_Text(m_Stages[i], &assets->allocator, M_TitleField(assets, i)));
    }
    for (size_t i = 0; i < 12; i++) {
        MUST(M_Text(
            m_Music[i], &assets->allocator, M_TitleField(assets, 6 + i)));
    }
    MUST(M_Text(m_Blank, &assets->allocator, M_TitleField(assets, 18)));
    MUST(M_Text(m_MusicBlank, &assets->allocator, M_TitleField(assets, 19)));
    return OK;
}

RESULT Scripts_LoadStageTitles(
    const ALLOCATOR *const allocator, STAGE_TITLE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    out->allocator = *allocator;
    const RESULT result = M_LoadTitles(out);
    if (!IS_OK(result)) {
        Scripts_FreeStageTitles(out);
    }
    return result;
}

void Scripts_FreeStageTitles(STAGE_TITLE_ASSETS *const assets)
{
    for (size_t i = 0; i < 20; i++) {
        const TEXT_STRING *const text = M_TitleField(assets, i);
        if (text->text != nullptr) {
            Allocator_Free(
                &assets->allocator, (void *)text->text, strlen(text->text) + 1);
        }
        Allocator_Free(
            &assets->allocator, (void *)text->characters,
            (size_t)text->count * sizeof(*text->characters));
    }
    memset(assets, 0, sizeof(*assets));
}

RESULT Scripts_LoadMusicComments(
    VFS *const files, const FONTS_GLYPH_LOADER *const font,
    const ALLOCATOR *const allocator, const size_t track_count,
    const size_t lines_per_track, FONTS_TEXT *const out)
{
    READER comments;
    MUST(Vfs_Open(files, "music.txt", VFS_STREAM, &comments));
    RESULT result = OK;
    for (size_t i = 0; i < track_count * lines_per_track && IS_OK(result);
         i++) {
        READER field = Reader_Slice(&comments, 42);
        result = Fonts_ReadGlyphs(&field, 40, font, allocator, &out[i]);
        Reader_Close(&field);
    }
    Reader_Close(&comments);
    return result;
}
