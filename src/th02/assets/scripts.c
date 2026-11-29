#include "th02/assets/scripts.h"

#include "th02/display/text.h"

#include "core/base/assert.h"

#include <string.h>

// MAIN.EXE's five pause labels (DGROUP), Shift-JIS, in PAUSE_MENU_DRAW_KIND
// order (Resume, Quit, Prompt, No, Yes), baked in without their zero
// terminator.
static const uint8_t m_Resume[] = { 0x83, 0x51, 0x81, 0x5b, 0x83,
                                    0x80, 0x8d, 0xc4, 0x8a, 0x4a };
static const uint8_t m_Quit[] = { 0x83, 0x51, 0x81, 0x5b, 0x83,
                                  0x80, 0x8f, 0x49, 0x97, 0xb9 };
static const uint8_t m_Prompt[] = {
    0x82, 0xd9, 0x82, 0xf1, 0x82, 0xc6, 0x82, 0xc9, 0x8f, 0x49, 0x97,
    0xb9, 0x82, 0xb5, 0x82, 0xbf, 0x82, 0xe1, 0x82, 0xa4, 0x82, 0xcc,
};

static const uint8_t m_No[] = {
    0x82, 0xa4, 0x82, 0xbb, 0x82, 0xc5, 0x82, 0xb7, 0x81, 0x42, 0x82,
    0xb7, 0x82, 0xdd, 0x82, 0xdc, 0x82, 0xb9, 0x82, 0xf1, 0x81, 0x42,
};

static const uint8_t m_Yes[] = {
    0x81, 0x40, 0x81, 0x40, 0x82, 0xcd, 0x82, 0xa2, 0x81, 0x41, 0x82,
    0xe2, 0x82, 0xdf, 0x82, 0xdc, 0x82, 0xb7, 0x81, 0x42, 0x81, 0x40,
};

static RESULT M_Text(
    const uint8_t *const bytes, const size_t size,
    const ALLOCATOR *const allocator, TRAM_TEXT *const out)
{
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    const RESULT result = Fields_ReadTram(&reader, size, allocator, out);
    Reader_Close(&reader);
    return result;
}

static RESULT M_LoadPause(PAUSE_MENU_ASSETS *const assets)
{
    MUST(M_Text(
        m_Resume, sizeof(m_Resume), &assets->allocator, &assets->labels[0]));
    MUST(
        M_Text(m_Quit, sizeof(m_Quit), &assets->allocator, &assets->labels[1]));
    MUST(M_Text(
        m_Prompt, sizeof(m_Prompt), &assets->allocator, &assets->labels[2]));
    MUST(M_Text(m_No, sizeof(m_No), &assets->allocator, &assets->labels[3]));
    MUST(M_Text(m_Yes, sizeof(m_Yes), &assets->allocator, &assets->labels[4]));
    return OK;
}

RESULT Scripts_LoadPauseLabels(
    const ALLOCATOR *const allocator, PAUSE_MENU_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    out->allocator = *allocator;
    const RESULT result = M_LoadPause(out);
    if (!IS_OK(result)) {
        Scripts_FreePauseLabels(out);
    }
    return result;
}

void Scripts_FreePauseLabels(PAUSE_MENU_ASSETS *const assets)
{
    for (size_t i = 0; i < ARRAY_SIZE(assets->labels); i++) {
        const TRAM_TEXT *const text = &assets->labels[i];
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

static TRAM_TEXT *M_Field(STAGE_BONUS_ASSETS *const assets, const size_t index)
{
    if (index < ARRAY_SIZE(assets->labels)) {
        return &assets->labels[index];
    }
    return index == 10 ? &assets->point
        : index == 11  ? &assets->times
                       : &assets->equals;
}

// MAIN.EXE's 13 bonus/Extra labels (DGROUP), Shift-JIS, baked in verbatim
// without their zero terminator (Fields_ReadTram takes an explicit size).
static const uint8_t m_Labels[][12] = {
    { 0x20, 0x93, 0xef, 0x88, 0xd5, 0x93, 0x78 },
    { 0x83, 0x58, 0x83, 0x65, 0x81, 0x5b, 0x83, 0x57 },
    { 0x83, 0x7b, 0x83, 0x80 },
    { 0x83, 0x7e, 0x83, 0x58 },
    { 0xe8, 0xcb, 0x8c, 0x82, 0x8f, 0x89, 0x8a, 0xfa, 0x90, 0x94 },
    { 0xe8, 0xcb, 0x96, 0xb2, 0x8f, 0x89, 0x8a, 0xfa, 0x90, 0x94 },
    { 0x83, 0x4e, 0x83, 0x8a, 0x83, 0x41 },
    { 0x83, 0x7e, 0x83, 0x58, 0x89, 0xf1, 0x90, 0x94 },
    { 0x83, 0x7b, 0x83, 0x80, 0x89, 0xf1, 0x90, 0x94 },
    { 0x83, 0x4e, 0x83, 0x8a, 0x83, 0x41, 0x83, 0x5e, 0x83, 0x43, 0x83, 0x80 },
};

static const uint8_t m_Point[] = { 0x93, 0x5f };
static const uint8_t m_Times[] = { 0x81, 0x7e };
static const uint8_t m_Equals[] = { 0x81, 0x81 };
static const uint8_t m_LabelSizes[10] = { 7, 8, 4, 4, 10, 10, 6, 8, 8, 12 };

static RESULT M_LoadBonus(STAGE_BONUS_ASSETS *const assets)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Labels); i++) {
        MUST(M_Text(
            m_Labels[i], m_LabelSizes[i], &assets->allocator,
            M_Field(assets, i)));
    }
    MUST(M_Text(m_Point, sizeof(m_Point), &assets->allocator, &assets->point));
    MUST(M_Text(m_Times, sizeof(m_Times), &assets->allocator, &assets->times));
    MUST(M_Text(
        m_Equals, sizeof(m_Equals), &assets->allocator, &assets->equals));
    return OK;
}

RESULT Scripts_LoadBonusLabels(
    const ALLOCATOR *const allocator, STAGE_BONUS_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    out->allocator = *allocator;
    const RESULT result = M_LoadBonus(out);
    if (!IS_OK(result)) {
        Scripts_FreeBonusLabels(out);
    }
    return result;
}

void Scripts_FreeBonusLabels(STAGE_BONUS_ASSETS *const assets)
{
    for (size_t i = 0; i < 13; i++) {
        const TRAM_TEXT *const text = M_Field(assets, i);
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
            MUST(Fields_ReadTram(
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
        Fields_ReadTram(&reader, sizeof(blank), &out->allocator, &out->blank);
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
    const ALLOCATOR *const allocator, const TRAM_TEXT *const text)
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
    FAIL_IF(stage > 5, "Invalid dialogue stage");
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

static RESULT M_Digit(const uint8_t *const bytes, TRAM_CHARACTER *const digit)
{
    READER reader;
    Reader_OpenBuffer(&reader, bytes, 2, nullptr);
    TRAM_TEXT text;
    const RESULT result = Fields_ReadTram(&reader, 2, &g_HeapAllocator, &text);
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
    READER *const reader, const DRAW_TEXT_FONT *const font,
    const ALLOCATOR *const allocator, ENDING_TEXT_SCRIPT *const out)
{
    *out = (ENDING_TEXT_SCRIPT) {};
    MUST(Reader_Result(reader));
    const size_t size = Reader_Remaining(reader);
    FAIL_IF(
        size == 0 || size % 46 != 0 || size / 46 > 100,
        "Invalid ending text record count");
    const size_t count = size / 46;
    DRAW_TEXT *const lines =
        Allocator_AllocZ(allocator, count * sizeof(*lines));
    for (size_t i = 0; i < count; i++) {
        READER field = Reader_Slice(reader, 46);
        const RESULT result = Fields_ReadGlyphs(
            &field, ENDING_TEXT_LINE_BYTES, font, allocator, &lines[i]);
        Reader_Close(&field);
        MUST(result);
    }
    *out = (ENDING_TEXT_SCRIPT) { lines, (uint16_t)count };
    return OK;
}

RESULT Scripts_LoadEndingVerdict(
    READER *const story, READER *const titles, const DRAW_TEXT_FONT *const font,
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
    DRAW_TEXT *const lines = Allocator_AllocZ(allocator, 12 * sizeof(*lines));
    for (size_t i = 0; i < 12 && IS_OK(result); i++) {
        READER string;
        Reader_OpenBuffer(&string, bytes + i * 46, size + 1 - i * 46, nullptr);
        result = Fields_ReadGlyphs(
            &string, Reader_Remaining(&string), font, allocator, &lines[i]);
        Reader_Close(&string);
    }
    Mem_Free(bytes);
    MUST(result);
    *out = (ENDING_TEXT_SCRIPT) { lines, 12 };
    return OK;
}

// MAINE.EXE's twenty credits/version/verdict labels (DGROUP), Shift-JIS,
// baked in without their zero terminator, in ENDING_LABEL order.
static const uint8_t m_EndingLabels[ENDING_LABEL_COUNT][42] = {
    { 0x76, 0x65, 0x72, 0x20, 0x31, 0x2e, 0x30, 0x30 },
    { 0x95, 0x95, 0x96, 0x82, 0x98, 0x5e, 0x81, 0x40, 0x81, 0x40,
      0x82, 0x72, 0x82, 0x73, 0x82, 0x60, 0x82, 0x65, 0x82, 0x65 },
    { 0x83, 0x76, 0x83, 0x8d, 0x83, 0x4f, 0x83, 0x89, 0x83, 0x80, 0x81,
      0x40, 0x81, 0x40, 0x81, 0x40, 0x82, 0x79, 0x82, 0x74, 0x82, 0x6d },
    { 0x83, 0x4f, 0x83, 0x89, 0x83, 0x74, 0x83, 0x42, 0x83, 0x62,
      0x83, 0x4e, 0x81, 0x40, 0x82, 0x79, 0x82, 0x74, 0x82, 0x6d },
    { 0x81, 0x40, 0x81, 0x40, 0x81, 0x40, 0x81, 0x40, 0x81, 0x40, 0x81,
      0x40, 0x81, 0x40, 0x8d, 0x82, 0x95, 0x8d, 0x93, 0xfa, 0x8c, 0xfc },
    { 0x81, 0x40, 0x81, 0x40, 0x81, 0x40, 0x81, 0x40, 0x81,
      0x69, 0x83, 0x49, 0x81, 0x5b, 0x83, 0x8b, 0x83, 0x4e,
      0x83, 0x8a, 0x83, 0x41, 0x89, 0xe6, 0x81, 0x6a },
    { 0x82, 0x6c, 0x82, 0x74, 0x82, 0x72, 0x82, 0x68, 0x82, 0x62,
      0x81, 0x40, 0x81, 0x40, 0x82, 0x79, 0x82, 0x74, 0x82, 0x6d },
    { 0x82, 0x73, 0x82, 0x64, 0x82, 0x72, 0x82, 0x73, 0x81, 0x40, 0x82,
      0x6f, 0x82, 0x6b, 0x82, 0x60, 0x82, 0x78, 0x82, 0x64, 0x82, 0x71 },
    { 0x81, 0x40, 0x81, 0x40, 0x81, 0x40, 0x81, 0x40, 0x82, 0xa9, 0x82, 0xa8,
      0x82, 0xe9 },
    { 0x81, 0x40, 0x81, 0x40, 0x81, 0x40, 0x81, 0x40, 0x82, 0x62, 0x81, 0x7c,
      0x82, 0x76 },
    { 0x81, 0x40, 0x81, 0x40, 0x20, 0x8e, 0x52, 0x93, 0x63, 0x81, 0x40, 0x8c,
      0x62, 0x88, 0xea, 0x98, 0x59 },
    { 0x20, 0x82, 0xbb, 0x82, 0xcc, 0x91, 0xbc, 0x91, 0xe5, 0x90, 0xa8,
      0x82, 0xcc, 0x82, 0xdd, 0x82, 0xc8, 0x82, 0xb3, 0x82, 0xf1 },
    { 0x82, 0x73, 0x82, 0x88, 0x82, 0x81, 0x82, 0x8e, 0x82, 0x8b, 0x81,
      0x40, 0x82, 0x99, 0x82, 0x8f, 0x82, 0x95, 0x81, 0x40, 0x82, 0x86,
      0x82, 0x8f, 0x82, 0x92, 0x81, 0x40, 0x82, 0x90, 0x82, 0x8c, 0x82,
      0x81, 0x82, 0x99, 0x82, 0x89, 0x82, 0x8e, 0x82, 0x87 },
    { 0x81, 0x40, 0x8d, 0xc5, 0x8f, 0x49, 0x93, 0xbe, 0x93, 0x5f },
    { 0x83, 0x52, 0x83, 0x93, 0x83, 0x65, 0x83, 0x42, 0x83, 0x6a, 0x83, 0x85,
      0x81, 0x5b },
    { 0x81, 0x40, 0x20, 0x83, 0x89, 0x83, 0x93, 0x83, 0x4e },
    { 0x83, 0x76, 0x83, 0x8c, 0x83, 0x43, 0x83, 0x84, 0x81, 0x5b, 0x8f, 0x89,
      0x8a, 0xfa },
    { 0x20, 0x97, 0xec, 0x8c, 0x82, 0x8f, 0x89, 0x8a, 0xfa, 0x90, 0x94 },
    { 0x82, 0xa0, 0x82, 0xc8, 0x82, 0xbd, 0x82, 0xcc, 0x98, 0x72, 0x91, 0x4f },
    { 0x82, 0x50, 0x82, 0x58, 0x82, 0x58, 0x82, 0x56, 0x81, 0x40, 0x82, 0x79,
      0x82, 0x74, 0x82, 0x6d, 0x20, 0x20, 0x28, 0x41, 0x6d, 0x75, 0x73, 0x65,
      0x6d, 0x65, 0x6e, 0x74, 0x20, 0x4d, 0x61, 0x6b, 0x65, 0x72, 0x73, 0x29 },
};

static const uint8_t m_EndingLabelSizes[ENDING_LABEL_COUNT] = {
    8,  20, 22, 20, 22, 26, 20, 22, 14, 14,
    17, 21, 42, 10, 14, 9,  14, 11, 12, 36,
};

// The ending program's four gaiji rank labels, raw TRAM/graphic bytes
// (DGROUP+0x90), zero-terminated at byte 7 of each 8-byte row.
static const uint8_t m_EndingRanks[4][8] = {
    { 0xcf, 0xcf, 0xae, 0xaa, 0xbc, 0xc2, 0xcf, 0 },
    { 0xcf, 0xb6, 0xb8, 0xbb, 0xb7, 0xaa, 0xb5, 0 },
    { 0xcf, 0xcf, 0xb1, 0xaa, 0xbb, 0xad, 0xcf, 0 },
    { 0xb5, 0xbe, 0xb6, 0xaa, 0xbd, 0xb2, 0xac, 0 },
};

RESULT Scripts_LoadEndingLabels(
    const DRAW_TEXT_FONT *const font, const ALLOCATOR *const allocator,
    ENDING_LABELS *const out)
{
    memset(out, 0, sizeof(*out));
    ENDING_LABELS labels = {};
    for (size_t i = 0; i < ENDING_LABEL_COUNT; i++) {
        READER reader;
        Reader_OpenBuffer(
            &reader, m_EndingLabels[i], m_EndingLabelSizes[i], nullptr);
        const RESULT result = Fields_ReadGlyphs(
            &reader, m_EndingLabelSizes[i], font, allocator, &labels.text[i]);
        Reader_Close(&reader);
        MUST(result);
    }
    memcpy(labels.ranks, m_EndingRanks, sizeof(labels.ranks));
    *out = labels;
    return OK;
}

static const uint8_t m_StageLabel[16] = {
    188, 189, 170, 176, 174, 161, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

static const uint8_t m_ExtraLabel[16] = {
    174, 193, 189, 187, 170, 207, 207, 188, 189, 170, 176, 174, 0, 0, 0, 0,
};

static const uint8_t m_DemoLabel[10] = {
    173, 174, 183, 184, 207, 185, 181, 170, 194, 0,
};

static const uint8_t m_Halfwidths[6] = { 10, 13, 11, 12, 13, 13 };

// The six stage titles and twelve music titles, Shift-JIS, pointed to by
// MAIN.EXE's two offset tables (0xc8, 0xb0); baked in by content instead,
// each with its original zero-terminated length.
static const uint8_t m_Stages[6][27] = {
    { 0x8e, 0x87, 0x96, 0xec, 0x81, 0x40, 0x81, 0x60, 0x20, 0x50,
      0x75, 0x72, 0x70, 0x6c, 0x65, 0x20, 0x44, 0x61, 0x77, 0x6e },
    { 0x97, 0x8b, 0x8f, 0x62, 0x81, 0x40, 0x81, 0x60, 0x4d,
      0x69, 0x64, 0x6e, 0x69, 0x67, 0x68, 0x74, 0x20, 0x52,
      0x61, 0x69, 0x6e, 0x73, 0x74, 0x6f, 0x72, 0x6d },
    { 0x8d, 0x67, 0x96, 0xb2, 0x81, 0x40, 0x81, 0x60, 0x20, 0x53, 0x63,
      0x61, 0x72, 0x6c, 0x65, 0x74, 0x20, 0x44, 0x72, 0x65, 0x61, 0x6d },
    { 0x97, 0xec, 0x96, 0x82, 0x81, 0x40, 0x81, 0x60, 0x52, 0x65, 0x76, 0x65,
      0x6e, 0x67, 0x65, 0x66, 0x75, 0x6c, 0x20, 0x47, 0x68, 0x6f, 0x73, 0x74 },
    { 0x95, 0x95, 0x96, 0x82, 0x81, 0x40, 0x81, 0x60, 0x93,
      0x8c, 0x95, 0xfb, 0x95, 0x95, 0x96, 0x82, 0x98, 0x5e,
      0x20, 0x61, 0x6e, 0x64, 0x20, 0x2e, 0x2e, 0x2e },
    { 0x88, 0xd9, 0x8b, 0xf3, 0x81, 0x40, 0x81, 0x60, 0x66,
      0x6f, 0x72, 0x20, 0x4c, 0x75, 0x6e, 0x61, 0x74, 0x69,
      0x63, 0x20, 0x47, 0x61, 0x6d, 0x65, 0x72, 0x73 },
};

static const uint8_t m_StageSizes[6] = { 20, 26, 22, 24, 26, 26 };
static const uint8_t m_Music[12][24] = {
    { 0x81, 0x40, 0x20, 0x94, 0x8e, 0x97, 0xed, 0x81, 0x40, 0x81, 0x60, 0x45,
      0x61, 0x73, 0x74, 0x65, 0x72, 0x6e, 0x20, 0x57, 0x69, 0x6e, 0x64, 0x20 },
    { 0x81, 0x40, 0x20, 0x20, 0x53, 0x68, 0x65, 0x27, 0x73, 0x20, 0x69, 0x6e,
      0x20, 0x61, 0x20, 0x74, 0x65, 0x6d, 0x70, 0x65, 0x72, 0x21, 0x21, 0x20 },
    { 0x81, 0x40, 0x20, 0x20, 0x20, 0x45, 0x6e, 0x64, 0x20, 0x6f, 0x66, 0x20,
      0x44, 0x61, 0x79, 0x6c, 0x69, 0x67, 0x68, 0x74, 0x81, 0x40, 0x20, 0x20 },
    { 0x20, 0x20, 0x20, 0x81, 0x40, 0x20, 0x82, 0xe2, 0x82, 0xdd, 0x82, 0xcc,
      0x82, 0xbf, 0x82, 0xa9, 0x82, 0xe7, 0x81, 0x40, 0x81, 0x40, 0x20, 0x20 },
    { 0x81, 0x40, 0x81, 0x40, 0x81, 0x40, 0x81, 0x40, 0x81, 0x40, 0x8c, 0xb6,
      0x96, 0xb2, 0x8a, 0x45, 0x81, 0x40, 0x81, 0x40, 0x81, 0x40, 0x81, 0x40 },
    { 0x20, 0x81, 0x40, 0x81, 0x40, 0x81, 0x40, 0x8e, 0x80, 0x82, 0xf0, 0x93,
      0x71, 0x82, 0xb5, 0x82, 0xc4, 0x81, 0x40, 0x81, 0x40, 0x81, 0x40, 0x20 },
    { 0x82, 0xd0, 0x82, 0xe0, 0x82, 0xeb, 0x82, 0xac, 0x81, 0x41, 0x82, 0xde,
      0x82, 0xe7, 0x82, 0xb3, 0x82, 0xab, 0x82, 0xc9, 0x82, 0xe0, 0x82, 0xa6 },
    { 0x20, 0x20, 0x20, 0x81, 0x40, 0x20, 0x97, 0xf6, 0x90, 0x46, 0x83, 0x7d,
      0x83, 0x57, 0x83, 0x62, 0x83, 0x4e, 0x20, 0x81, 0x40, 0x20, 0x20, 0x20 },
    { 0x81, 0x40, 0x93, 0x8c, 0x95, 0xfb, 0x95, 0x95, 0x96, 0x82, 0x98, 0x5e,
      0x81, 0x40, 0x81, 0x60, 0x97, 0x48, 0x8c, 0xb6, 0x97, 0x90, 0x95, 0x91 },
    { 0x20, 0x20, 0x20, 0x43, 0x6f, 0x6d, 0x70, 0x6c, 0x65, 0x74, 0x65, 0x20,
      0x44, 0x61, 0x72, 0x6b, 0x6e, 0x65, 0x73, 0x73, 0x20, 0x20, 0x20, 0x20 },
    { 0x20, 0x20, 0x20, 0x81, 0x40, 0x20, 0x83, 0x47, 0x83, 0x4c, 0x83, 0x58,
      0x83, 0x67, 0x83, 0x89, 0x83, 0x89, 0x83, 0x75, 0x20, 0x20, 0x20, 0x20 },
    { 0x20, 0x20, 0x90, 0xed, 0x8e, 0xd4, 0x82, 0xde, 0x82, 0xb7, 0x82, 0xdf,
      0x82, 0xcc, 0x82, 0xdd, 0x82, 0xe9, 0x82, 0xe4, 0x82, 0xdf, 0x20, 0x20 },
};

static const uint8_t m_Blank[49] = {
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
};

static const uint8_t m_MusicBlank[27] = {
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
};

static TRAM_TEXT *M_TitleField(
    STAGE_TITLE_ASSETS *const assets, const size_t index)
{
    return index < 6  ? &assets->stages[index]
        : index < 18  ? &assets->music[index - 6]
        : index == 18 ? &assets->blank
                      : &assets->music_blank;
}

static RESULT M_LoadTitles(STAGE_TITLE_ASSETS *const assets)
{
    memcpy(assets->stage_label, m_StageLabel, sizeof(assets->stage_label));
    memcpy(assets->extra_label, m_ExtraLabel, sizeof(assets->extra_label));
    memcpy(assets->demo_label, m_DemoLabel, sizeof(assets->demo_label));
    memcpy(assets->halfwidths, m_Halfwidths, sizeof(assets->halfwidths));
    for (size_t i = 0; i < 6; i++) {
        MUST(M_Text(
            m_Stages[i], m_StageSizes[i], &assets->allocator,
            M_TitleField(assets, i)));
    }
    for (size_t i = 0; i < 12; i++) {
        MUST(M_Text(
            m_Music[i], sizeof(m_Music[i]), &assets->allocator,
            M_TitleField(assets, 6 + i)));
    }
    MUST(M_Text(
        m_Blank, sizeof(m_Blank), &assets->allocator,
        M_TitleField(assets, 18)));
    MUST(M_Text(
        m_MusicBlank, sizeof(m_MusicBlank), &assets->allocator,
        M_TitleField(assets, 19)));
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
        const TRAM_TEXT *const text = M_TitleField(assets, i);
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
    VFS *const files, const DRAW_TEXT_FONT *const font,
    const ALLOCATOR *const allocator, const size_t track_count,
    const size_t lines_per_track, DRAW_TEXT *const out)
{
    READER comments;
    MUST(Vfs_Open(files, "music.txt", VFS_STREAM, &comments));
    RESULT result = OK;
    for (size_t i = 0; i < track_count * lines_per_track && IS_OK(result);
         i++) {
        READER field = Reader_Slice(&comments, 42);
        result = Fields_ReadGlyphs(&field, 40, font, allocator, &out[i]);
        Reader_Close(&field);
    }
    Reader_Close(&comments);
    return result;
}
