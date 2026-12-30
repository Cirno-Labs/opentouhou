#include "th02/assets/loaders/scripts.h"

#include "th02/display/text.h"
#include "th02/session.h"
#include "th02/strings.h"

#include "core/base/assert.h"
#include "core/text/font_rom.h"

#include <string.h>

static RESULT M_Text(
    const char *const text, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, FONTS_TRAM_TEXT *const out)
{
    char *bytes;
    MUST(FontRom_Encode(text, strlen(text), &bytes));
    const size_t size = strlen(bytes);
    READER reader;
    Reader_OpenBuffer(&reader, (const uint8_t *)bytes, size, nullptr);
    const RESULT result =
        FontAssets_ReadTramText(&reader, size, font, allocator, out);
    Reader_Close(&reader);
    Mem_Free(bytes);
    return result;
}

static void M_FreeText(
    const ALLOCATOR *const allocator, const FONTS_TRAM_TEXT *const text)
{
    Allocator_Free(
        allocator, (void *)text->glyphs,
        (size_t)text->count * sizeof(*text->glyphs));
}

static RESULT M_LoadPause(
    const TEXT_FONT *const font, PAUSE_ASSETS *const assets)
{
    static const STRING labels[] = {
        STRING_PAUSE_RESUME,  STRING_PAUSE_QUIT,     STRING_PAUSE_QUIT_PROMPT,
        STRING_PAUSE_QUIT_NO, STRING_PAUSE_QUIT_YES,
    };
    for (size_t i = 0; i < ARRAY_SIZE(labels); i++) {
        const char *const text = g_Strings[labels[i]];
        MUST(M_Text(text, font, &assets->allocator, &assets->labels[i]));
    }
    return OK;
}

static void M_FreePauseLabels(PAUSE_ASSETS *const assets)
{
    for (size_t i = 0; i < ARRAY_SIZE(assets->labels); i++) {
        M_FreeText(&assets->allocator, &assets->labels[i]);
    }
    memset(assets, 0, sizeof(*assets));
}

RESULT Scripts_LoadPauseLabels(
    const TEXT_FONT *const font, const ALLOCATOR *const allocator,
    PAUSE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    out->allocator = *allocator;
    const RESULT result = M_LoadPause(font, out);
    if (!IS_OK(result)) {
        M_FreePauseLabels(out);
    }
    return result;
}

static FONTS_TRAM_TEXT *M_Field(BONUS_ASSETS *const assets, const size_t index)
{
    if (index < ARRAY_SIZE(assets->labels)) {
        return &assets->labels[index];
    }
    return index == 10 //
        ? &assets->point
        : index == 11 //
            ? &assets->times
            : &assets->equals;
}

static const STRING m_Labels[] = {
    STRING_BONUS_DIFFICULTY, STRING_BONUS_STAGE,       STRING_BONUS_BOMBS,
    STRING_BONUS_MISSES,     STRING_BONUS_START_BOMBS, STRING_BONUS_START_LIVES,
    STRING_BONUS_CLEAR,      STRING_BONUS_MISS_COUNT,  STRING_BONUS_BOMB_COUNT,
    STRING_BONUS_CLEAR_TIME,
};

static const char m_Times[] = "×";
static const char m_Equals[] = "＝";

static RESULT M_LoadBonus(
    const TEXT_FONT *const font, BONUS_ASSETS *const assets)
{
    const ALLOCATOR *const allocator = &assets->allocator;
    for (size_t i = 0; i < ARRAY_SIZE(m_Labels); i++) {
        const char *const text = g_Strings[m_Labels[i]];
        MUST(M_Text(text, font, allocator, M_Field(assets, i)));
    }
    const char *const point = g_Strings[STRING_BONUS_POINTS];
    MUST(M_Text(point, font, allocator, &assets->point));
    MUST(M_Text(m_Times, font, allocator, &assets->times));
    MUST(M_Text(m_Equals, font, allocator, &assets->equals));
    return OK;
}

static void M_FreeBonusLabels(BONUS_ASSETS *const assets)
{
    for (size_t i = 0; i < 13; i++) {
        M_FreeText(&assets->allocator, M_Field(assets, i));
    }
    memset(assets, 0, sizeof(*assets));
}

RESULT Scripts_LoadBonusLabels(
    const TEXT_FONT *const font, const ALLOCATOR *const allocator,
    BONUS_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    out->allocator = *allocator;
    const RESULT result = M_LoadBonus(font, out);
    if (!IS_OK(result)) {
        M_FreeBonusLabels(out);
    }
    return result;
}

static RESULT M_Boxes(
    READER *const reader, const TEXT_FONT *const font,
    DIALOGUE_ASSETS *const out)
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
            MUST(FontAssets_ReadTramText(
                reader, 36, font, &out->allocator,
                &out->boxes[box].lines[line]));
            Reader_Skip(reader, 4);
        }
    }
    return Reader_Result(reader);
}

static RESULT M_LoadDialogue(
    VFS *const files, const TEXT_FONT *const font, DIALOGUE_ASSETS *const out,
    const uint8_t stage)
{
    char path[] = "stage0.txt";
    path[5] += stage;
    READER reader;
    MUST(Vfs_Open(files, path, VFS_IN_MEMORY, &reader));
    const RESULT boxes = M_Boxes(&reader, font, out);
    Reader_Close(&reader);
    MUST(boxes);
    uint8_t blank[36];
    for (size_t i = 0; i < sizeof(blank); i += 2) {
        blank[i] = 0x81;
        blank[i + 1] = 0x40;
    }
    Reader_OpenBuffer(&reader, blank, sizeof(blank), nullptr);
    const RESULT text = FontAssets_ReadTramText(
        &reader, sizeof(blank), font, &out->allocator, &out->blank);
    Reader_Close(&reader);
    MUST(text);
    MUST(Vfs_Open(files, "miko_k.mpn", VFS_IN_MEMORY, &reader));
    const RESULT faces = Tiles_LoadSheet(&reader, &out->allocator, &out->faces);
    Reader_Close(&reader);
    MUST(faces);
    FAIL_IF(out->faces.count < 191, "Missing dialogue portrait tiles");
    return OK;
}

static void M_FreeDialogue(DIALOGUE_ASSETS *const assets)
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

RESULT Scripts_LoadDialogue(
    VFS *const files, const uint8_t stage, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, DIALOGUE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(stage >= STAGE_COUNT, "Invalid dialogue stage");
    out->allocator = *allocator;
    const RESULT result = M_LoadDialogue(files, font, out, stage);
    if (!IS_OK(result)) {
        M_FreeDialogue(out);
    }
    return result;
}

static const uint8_t m_Counts[12] = { 16, 8, 22, 11, 8, 3, 16, 4, 0, 0, 22, 6 };
static const uint8_t m_Faces[12][22] = {
    { 0, 96, 51, 96, 9, 96, 0, 96, 99, 99, 48, 12, 99, 99, 6, 99 },
    { 99, 99, 57, 96, 3, 99, 9, 96 },
    {
        102, 102, 57, 60,  102, 102, 60,  9, 150, 54, 102,
        102, 96,  54, 102, 60,  9,   102, 9, 150, 57, 150,
    },
    { 9, 54, 57, 9, 96, 150, 57, 96, 54, 96, 12 },
    { 6, 96, 96, 12, 96, 51, 96 },
    { 12, 96, 12 },
    { 105, 6, 96, 12, 6, 6, 105, 105, 12, 96, 6, 6, 105, 105, 105, 105 },
    { 147, 0, 96 },
    { 0 },
    { 0 },
    {
        153, 0,   153, 3,   153, 6,  153, 153, 153, 57, 153,
        57,  153, 57,  153, 153, 57, 153, 12,  96,  12, 153,
    },
    { 9, 156, 9, 96, 96, 12 },
};

static const uint8_t m_Stage4Intro[8] = { 57, 96, 96, 57, 96, 57, 96, 57 };
static const uint8_t m_Stage4Marisa[11] = {
    57, 144, 6, 144, 144, 144, 6, 144, 96, 0, 96,
};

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

static const uint8_t m_DigitCodes[10][2] = {
    { 0x82, 0x4f }, { 0x82, 0x50 }, { 0x82, 0x51 }, { 0x82, 0x52 },
    { 0x82, 0x53 }, { 0x82, 0x54 }, { 0x82, 0x55 }, { 0x82, 0x56 },
    { 0x82, 0x57 }, { 0x82, 0x58 },
};

static RESULT M_Digit(
    const uint8_t *const bytes, const TEXT_FONT *const font,
    FONTS_TRAM_GLYPH *const digit)
{
    READER reader;
    Reader_OpenBuffer(&reader, bytes, 2, nullptr);
    FONTS_TRAM_TEXT text;
    const RESULT result =
        FontAssets_ReadTramText(&reader, 2, font, &g_HeapAllocator, &text);
    Reader_Close(&reader);
    MUST(result);
    const bool valid = text.count == 1 && text.glyphs[0].full.advance == 16;
    if (valid) {
        *digit = text.glyphs[0];
    }
    M_FreeText(&g_HeapAllocator, &text);
    FAIL_IF(!valid, "Invalid dialogue numeral");
    return OK;
}

static RESULT M_LoadScripts(
    const TEXT_FONT *const font, DIALOGUE_SCRIPTS *const out)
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
        MUST(M_Digit(m_DigitCodes[i], font, &out->digits[i]));
    }
    return OK;
}

RESULT Scripts_LoadDialogueScripts(
    const TEXT_FONT *const font, DIALOGUE_SCRIPTS *const out)
{
    memset(out, 0, sizeof(*out));
    const RESULT result = M_LoadScripts(font, out);
    if (!IS_OK(result)) {
        memset(out, 0, sizeof(*out));
    }
    return result;
}

RESULT Scripts_LoadEndingStory(
    READER *const reader, const TEXT_FONT *const font,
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
        const RESULT result = FontAssets_ReadGlyphs(
            &field, ENDING_TEXT_LINE_BYTES, font, allocator, &lines[i]);
        Reader_Close(&field);
        MUST(result);
    }
    *out = (ENDING_TEXT_SCRIPT) { lines, (uint16_t)count };
    return OK;
}

RESULT Scripts_LoadEndingVerdict(
    READER *const story, READER *const titles, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, ENDING_TEXT_SCRIPT *const out)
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
        result = FontAssets_ReadGlyphs(
            &string, Reader_Remaining(&string), font, allocator, &lines[i]);
        Reader_Close(&string);
    }
    Mem_Free(bytes);
    MUST(result);
    *out = (ENDING_TEXT_SCRIPT) { lines, 12 };
    return OK;
}

static const STRING m_EndingLabels[ENDING_LABEL_COUNT] = {
    STRING_ENDING_VERSION,
    STRING_ENDING_CREDITS_TITLE,
    STRING_ENDING_CREDITS_PROGRAM,
    STRING_ENDING_CREDITS_GRAPHICS_1,
    STRING_ENDING_CREDITS_GRAPHICS_2,
    STRING_ENDING_CREDITS_GRAPHICS_3,
    STRING_ENDING_CREDITS_MUSIC,
    STRING_ENDING_CREDITS_TESTERS_1,
    STRING_ENDING_CREDITS_TESTERS_2,
    STRING_ENDING_CREDITS_TESTERS_3,
    STRING_ENDING_CREDITS_TESTERS_4,
    STRING_ENDING_CREDITS_TESTERS_5,
    STRING_ENDING_THANKS,
    STRING_ENDING_RESULT_FINAL_SCORE,
    STRING_ENDING_RESULT_CONTINUES,
    STRING_ENDING_RESULT_DIFFICULTY,
    STRING_ENDING_RESULT_START_LIVES,
    STRING_ENDING_RESULT_START_BOMBS,
    STRING_ENDING_RESULT_SKILL,
    STRING_ENDING_COPYRIGHT,
};

static RESULT M_Graphics(
    const char *const text, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, FONTS_TEXT *const out)
{
    char *bytes;
    MUST(FontRom_Encode(text, strlen(text), &bytes));
    const size_t size = strlen(bytes);
    READER reader;
    Reader_OpenBuffer(&reader, (const uint8_t *)bytes, size, nullptr);
    const RESULT result =
        FontAssets_ReadGlyphs(&reader, size, font, allocator, out);
    Reader_Close(&reader);
    Mem_Free(bytes);
    return result;
}

RESULT Scripts_LoadEndingLabels(
    const TEXT_FONT *const font, const ALLOCATOR *const allocator,
    ENDING_LABELS *const out)
{
    memset(out, 0, sizeof(*out));
    ENDING_LABELS labels = {};
    for (size_t i = 0; i < ENDING_LABEL_COUNT; i++) {
        const char *const text = g_Strings[m_EndingLabels[i]];
        MUST(M_Graphics(text, font, allocator, &labels.text[i]));
    }
    *out = labels;
    return OK;
}

static const STRING m_Stages[STAGE_COUNT] = {
    STRING_STAGE_TITLE_1, STRING_STAGE_TITLE_2, STRING_STAGE_TITLE_3,
    STRING_STAGE_TITLE_4, STRING_STAGE_TITLE_5, STRING_STAGE_TITLE_EXTRA,
};

static const STRING m_Music[STAGE_MUSIC_COUNT] = {
    STRING_STAGE_MUSIC_1,  STRING_STAGE_MUSIC_2,  STRING_STAGE_MUSIC_3,
    STRING_STAGE_MUSIC_4,  STRING_STAGE_MUSIC_5,  STRING_STAGE_MUSIC_6,
    STRING_STAGE_MUSIC_7,  STRING_STAGE_MUSIC_8,  STRING_STAGE_MUSIC_9,
    STRING_STAGE_MUSIC_10, STRING_STAGE_MUSIC_11, STRING_STAGE_MUSIC_12,
};

static const char m_Blank[] =
    "                                                ";

// The title fields in M_TitleField's order: stages, music, then the blank.
#define TITLE_MUSIC_FIRST STAGE_COUNT
#define TITLE_BLANK (TITLE_MUSIC_FIRST + STAGE_MUSIC_COUNT)
#define TITLE_FIELD_COUNT (TITLE_BLANK + 1)

static FONTS_TRAM_TEXT *M_TitleField(
    STAGE_TITLE_ASSETS *const assets, const size_t index)
{
    return index < TITLE_MUSIC_FIRST //
        ? &assets->stages[index]
        : index < TITLE_BLANK //
            ? &assets->music[index - TITLE_MUSIC_FIRST]
            : &assets->blank;
}

static RESULT M_EncodedSize(const char *const text, size_t *const out)
{
    char *bytes;
    MUST(FontRom_Encode(text, strlen(text), &bytes));
    *out = strlen(bytes);
    Mem_Free(bytes);
    return OK;
}

static RESULT M_LoadTitles(
    const TEXT_FONT *const font, STAGE_TITLE_ASSETS *const assets)
{
    const ALLOCATOR *const allocator = &assets->allocator;
    for (size_t i = 0; i < STAGE_COUNT; i++) {
        size_t size;
        const char *const title = g_Strings[m_Stages[i]];
        MUST(M_EncodedSize(title, &size));
        assets->halfwidths[i] = (uint8_t)(size / 2);
        MUST(M_Text(title, font, allocator, M_TitleField(assets, i)));
    }
    for (size_t i = 0; i < STAGE_MUSIC_COUNT; i++) {
        size_t size;
        const char *const music = g_Strings[m_Music[i]];
        MUST(M_EncodedSize(music, &size));
        FAIL_IF(
            size > STAGE_MUSIC_TITLE_MAX,
            "stage music title %zu is %zu cells, more than %d", i + 1, size,
            STAGE_MUSIC_TITLE_MAX);
        assets->music_widths[i] = (uint8_t)size;
        MUST(M_Text(
            music, font, allocator,
            M_TitleField(assets, TITLE_MUSIC_FIRST + i)));
    }
    MUST(M_Text(m_Blank, font, allocator, M_TitleField(assets, TITLE_BLANK)));
    return OK;
}

static void M_FreeStageTitles(STAGE_TITLE_ASSETS *const assets)
{
    for (size_t i = 0; i < TITLE_FIELD_COUNT; i++) {
        M_FreeText(&assets->allocator, M_TitleField(assets, i));
    }
    memset(assets, 0, sizeof(*assets));
}

RESULT Scripts_LoadStageTitles(
    const TEXT_FONT *const font, const ALLOCATOR *const allocator,
    STAGE_TITLE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    out->allocator = *allocator;
    const RESULT result = M_LoadTitles(font, out);
    if (!IS_OK(result)) {
        M_FreeStageTitles(out);
    }
    return result;
}

RESULT Scripts_LoadMusicComments(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, const size_t track_count,
    const size_t lines_per_track, FONTS_TEXT *const out)
{
    READER comments;
    MUST(Vfs_Open(files, "music.txt", VFS_STREAM, &comments));
    RESULT result = OK;
    for (size_t i = 0; i < track_count * lines_per_track && IS_OK(result);
         i++) {
        READER field = Reader_Slice(&comments, 42);
        result = FontAssets_ReadGlyphs(&field, 40, font, allocator, &out[i]);
        Reader_Close(&field);
    }
    Reader_Close(&comments);
    return result;
}
