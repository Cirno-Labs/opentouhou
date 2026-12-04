#include "th02/scenes/ending.h"

#include "th02/assets/sprites.h"
#include "th02/audio.h"
#include "th02/display/draw.h"
#include "th02/display/video.h"
#include "th02/program.h"
#include "th02/session.h"
#include "th02/wait.h"

#include "core/base/arena.h"
#include "core/base/assert.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/sprite_sheet.h"
#include "shell/game/files.h"

#include <string.h>

typedef enum {
    ENDING_TEXT_INPUT,
    ENDING_TEXT_DELAY,
    ENDING_TEXT_DONE,
} ENDING_TEXT_WAIT;

typedef struct {
    ENDING_TEXT_WAIT wait;
    uint16_t frames;
} ENDING_TEXT_EVENT;

typedef enum {
    ENDING_TEXT_BEGIN,
    ENDING_TEXT_REVEAL,
    ENDING_TEXT_REVEAL_WAIT,
    ENDING_TEXT_HOLD,
    ENDING_TEXT_HOLD_WAIT,
    ENDING_TEXT_FINISHED,
} ENDING_TEXT_PHASE;

typedef struct {
    const FONTS_TEXT *line;
    int16_t left;
    int16_t top;
    uint16_t length;
    uint16_t cursor;
    uint16_t frames_per_pair;
    uint16_t style;
    uint16_t keys;
    uint8_t holds;
    bool fast_forward;
    ENDING_TEXT_PHASE phase;
} ENDING_TEXT;

typedef struct {
    int16_t radii[5];
    uint8_t angles[5];
    uint8_t speed;
    uint8_t step;
} ENDING_ROTATION;

typedef enum {
    ENDING_CREDIT_PROGRAM,
    ENDING_CREDIT_GRAPHICS,
    ENDING_CREDIT_MUSIC,
    ENDING_CREDIT_TESTERS,
} ENDING_CREDIT;

typedef struct {
    const ENDING_REVEAL_MASKS *masks;
    int16_t left;
    int16_t top;
    uint16_t columns;
    uint8_t step;
} ENDING_REVEAL;

static const struct {
    ENDING_LABEL label;
    int16_t x;
    int16_t y;
} m_CreditLines[] = {
    { ENDING_LABEL_PROGRAM, 416, 192 },
    { ENDING_LABEL_GRAPHICS_1, 416, 192 },
    { ENDING_LABEL_GRAPHICS_2, 416, 224 },
    { ENDING_LABEL_GRAPHICS_3, 416, 240 },
    { ENDING_LABEL_MUSIC, 432, 192 },
    { ENDING_LABEL_TESTERS_1, 416, 192 },
    { ENDING_LABEL_TESTERS_2, 416, 224 },
    { ENDING_LABEL_TESTERS_3, 416, 248 },
    { ENDING_LABEL_TESTERS_4, 416, 272 },
    { ENDING_LABEL_TESTERS_5, 416, 296 },
};

static const uint8_t m_CreditSections[] = { 0, 1, 4, 5, 10 };

static const char *const m_StoryPaths[ENDING_STORY_COUNT] = {
    "end1.txt",
    "end2.txt",
};

static void M_DrawImage(
    const ENDING_IMAGES *const images, const ENDING_IMAGE image)
{
    ASSERT((uint32_t)image < ENDING_IMAGE_COUNT && g_DrawGrcg->mode == 0);
    const PI_IMAGE *const source = &images->images[image];
    ASSERT(source->pixels != nullptr);
    Video_PutImage8(
        g_DrawClip, source->pixels, (int16_t)source->width,
        (int16_t)source->height, 0, 0);
}

static void M_ApplyImagePalette(
    const ENDING_IMAGES *const images, const ENDING_IMAGE image)
{
    ASSERT((uint32_t)image < ENDING_IMAGE_COUNT);
    Palette_Import(images->images[image].palette);
    Palette_Show();
}

static void M_RecolorImage(
    const ENDING_IMAGES *const images, const ENDING_COLOR color)
{
    ASSERT((uint32_t)color < ENDING_COLOR_COUNT);
    READER reader;
    Reader_OpenBuffer(
        &reader, images->colors[color].bytes, images->colors[color].size,
        nullptr);
    const RESULT result = Palette_Recolor(&reader);
    Reader_Close(&reader);
    ASSERT(Result_Ignore(result));
    Palette_Show();
}

static ENDING_TEXT_EVENT M_Input(ENDING_TEXT *const text)
{
    text->phase =
        text->cursor < text->length ? ENDING_TEXT_REVEAL : ENDING_TEXT_HOLD;
    return (ENDING_TEXT_EVENT) { ENDING_TEXT_INPUT, 0 };
}

static void M_ClearText(void)
{
    Draw_ChargerSetColor(0);
    for (uint32_t y = 332; y < 348; y++) {
        for (uint32_t byte = 18; byte < 62; byte++) {
            Draw_MaskByte(y * 80 + byte, 255, 0);
        }
    }
    Draw_ChargerDisable();
}

static ENDING_TEXT_EVENT M_FinishText(ENDING_TEXT *const text)
{
    if (text->fast_forward) {
        M_ClearText();
    }
    text->phase = ENDING_TEXT_FINISHED;
    return (ENDING_TEXT_EVENT) { ENDING_TEXT_DONE, 0 };
}

static void M_PutText(
    const FONTS_TEXT *const line, const uint16_t bytes, const int16_t left,
    const int16_t top, const uint16_t style)
{
    int32_t count = 0;
    while (count < line->count
           && line->cells.characters[count].source_end <= bytes) {
        count++;
    }
    if (count < line->count) {
        const uint16_t previous =
            count == 0 ? 0 : line->cells.characters[count - 1].source_end;
        ASSERT(bytes == previous);
    }
    Draw_Text(line->glyphs, count, left, top, style);
}

static void M_BeginText(
    ENDING_TEXT *const text, const FONTS_TEXT *const line, const int16_t left,
    const int16_t top, const uint16_t length, const uint16_t frames_per_pair,
    const uint16_t style, const bool fast_forward)
{
    ASSERT(length <= 78 && length % 2 == 0);
    memset(text, 0, sizeof(*text));
    text->line = line;
    text->left = left;
    text->top = top;
    text->length = length;
    text->frames_per_pair = frames_per_pair;
    text->style = style;
    text->fast_forward = fast_forward;
    text->holds = 20;
}

// Keeps retail's counter resets on zero frames and fast-forward delays.
static ENDING_TEXT_EVENT M_StepText(
    ENDING_TEXT *const text, const INPUT_SAMPLE *const sample)
{
    if (text->phase == ENDING_TEXT_FINISHED) {
        return (ENDING_TEXT_EVENT) { ENDING_TEXT_DONE, 0 };
    }
    if (text->phase == ENDING_TEXT_BEGIN
        || text->phase == ENDING_TEXT_REVEAL_WAIT) {
        return M_Input(text);
    }
    if (text->phase == ENDING_TEXT_HOLD_WAIT) {
        return text->holds == 0 ? M_FinishText(text) : M_Input(text);
    }
    ASSERT(sample != nullptr);
    text->keys = Input_Sense(sample);
    const bool fast = text->fast_forward && text->keys != 0;
    if (text->phase == ENDING_TEXT_REVEAL) {
        const uint16_t cursor = text->cursor;
        text->cursor += 2;
        M_PutText(text->line, text->cursor, text->left, text->top, text->style);
        if (fast && (cursor & 3) == 0) {
            return M_Input(text);
        }
        text->phase = ENDING_TEXT_REVEAL_WAIT;
        return (ENDING_TEXT_EVENT) { ENDING_TEXT_DELAY,
                                     fast ? text->frames_per_pair / 3
                                          : text->frames_per_pair };
    }
    ASSERT(text->phase == ENDING_TEXT_HOLD && text->holds != 0);
    text->holds--;
    text->phase = ENDING_TEXT_HOLD_WAIT;
    return (ENDING_TEXT_EVENT) { ENDING_TEXT_DELAY, fast ? 0 : 2 };
}

static void M_RotatedRectangle(const int16_t radius, uint8_t angle)
{
    MATH16_VECTOR corners[4];
    for (size_t i = 0; i < ARRAY_SIZE(corners); i++) {
        corners[i].x = Math16_PolarX(192, radius, angle);
        corners[i].y = Math16_PolarY(200, radius, angle);
        angle = (uint8_t)(angle + (i % 2 == 0 ? 0x2f : 0x51));
    }
    for (size_t i = 0; i < ARRAY_SIZE(corners); i++) {
        const MATH16_VECTOR next = corners[(i + 1) % ARRAY_SIZE(corners)];
        Draw_Line(g_DrawClip, corners[i].x, corners[i].y, next.x, next.y);
    }
}

static void M_Score(
    const GAIJI *const gaiji, const int32_t score, const int16_t top)
{
    int32_t divisor = 10000000;
    bool significant = false;
    for (int16_t i = 0; i < 8; i++) {
        const int32_t digit = score / divisor % 10;
        divisor /= 10;
        significant |= digit != 0;
        if (significant) {
            Draw_Gaiji(
                gaiji, 192 + i * 16, top, (uint8_t)(0xa0 + digit), 15, false);
        }
    }
}

static uint8_t M_SkillTitle(const int16_t skill)
{
    if (skill == 100) {
        return 0;
    }
    if (skill >= 80) {
        return (uint8_t)(10 - skill / 10);
    }
    if (skill == 77) {
        return 3;
    }
    if (skill >= 70) {
        return 4;
    }
    return (uint8_t)(11 - skill / 10);
}

static void M_RevealCell(
    const uint16_t rows[16], const int16_t left, const int16_t top)
{
    Video_RestoreMask16(rows, left, top);
    Video_AccessPage(0);
    Draw_ChargerSetColor(0);
    Draw_ChargerDisable();
}

static void M_BeginRotation(
    ENDING_ROTATION *const rotation, const uint8_t speed, const uint8_t angle)
{
    memset(rotation, 0, sizeof(*rotation));
    rotation->speed = speed;
    for (size_t i = 0; i < ARRAY_SIZE(rotation->radii); i++) {
        rotation->radii[i] = 256;
        rotation->angles[i] = angle;
    }
}

static bool M_StepRotation(ENDING_ROTATION *const rotation)
{
    if (rotation->step > 20) {
        return true;
    }
    Draw_ChargerSetColor(0);
    if (rotation->step == 0 || rotation->step == 20) {
        Draw_BoxFill(g_DrawClip, 0, 0, 384, 399);
    }
    if (rotation->step == 20) {
        Draw_ChargerSetColor(15);
        Draw_Line(g_DrawClip, 356, 96, 356, 304);
        Draw_Line(g_DrawClip, 356, 304, 28, 304);
        Draw_Line(g_DrawClip, 28, 304, 28, 96);
        Draw_Line(g_DrawClip, 28, 96, 356, 96);
        Draw_ChargerDisable();
        Palette_SetTone(200);
        rotation->step++;
        return true;
    }
    M_RotatedRectangle(rotation->radii[0], rotation->angles[0]);
    rotation->radii[0] = rotation->radii[1];
    rotation->angles[0] = rotation->angles[1];
    Draw_ChargerSetColor(4);
    for (size_t i = 1; i < 4; i++) {
        M_RotatedRectangle(rotation->radii[i], rotation->angles[i]);
        rotation->radii[i] = rotation->radii[i + 1];
        rotation->angles[i] = rotation->angles[i + 1];
    }
    Draw_ChargerSetColor(15);
    if (rotation->step < 16) {
        rotation->radii[4] -= 4;
        rotation->angles[4] = (uint8_t)(rotation->angles[4] + rotation->speed);
    }
    M_RotatedRectangle(rotation->radii[4], rotation->angles[4]);
    rotation->step++;
    return false;
}

static RESULT M_LoadRevealMasks(
    VFS *const files, ENDING_REVEAL_MASKS *const out)
{
    memset(out, 0, sizeof(*out));
    uint8_t *verdict;
    size_t verdict_size;
    MUST(SpriteSheet_Load(
        files, "verdict.bmp", 16, 16, &g_HeapAllocator, &verdict,
        &verdict_size));
    RESULT result = OK;
    if (verdict_size != ENDING_REVEAL_STEPS * 16 * 2) {
        result = FAIL("Invalid verdict.bmp size");
    } else {
        for (size_t step = 0; step < ENDING_REVEAL_STEPS; step++) {
            for (size_t y = 0; y < 16; y++) {
                const uint16_t left = verdict[(step * 16 + y) * 2];
                const uint16_t right = verdict[(step * 16 + y) * 2 + 1];
                out->rows[step][y] = (uint16_t)(left << 8) | right;
            }
        }
    }
    Mem_Free(verdict);
    return result;
}

// Even an empty row takes three ten-frame waits.
static void M_BeginReveal(
    ENDING_REVEAL *const reveal, const ENDING_REVEAL_MASKS *const masks,
    const int16_t left, const int16_t top, const uint16_t columns)
{
    ASSERT(left >= 0 && left % 8 == 0);
    ASSERT((int32_t)left + (int32_t)columns * 16 <= VIDEO_WIDTH);
    ASSERT(top >= 0 && top <= VIDEO_HEIGHT - 16);
    memset(reveal, 0, sizeof(*reveal));
    reveal->masks = masks;
    reveal->left = left;
    reveal->top = top;
    reveal->columns = columns;
}

static bool M_StepReveal(ENDING_REVEAL *const reveal)
{
    if (reveal->step == ENDING_REVEAL_STEPS) {
        return true;
    }
    for (uint16_t column = 0; column < reveal->columns; column++) {
        M_RevealCell(
            reveal->masks->rows[reveal->step],
            (int16_t)(reveal->left + column * 16), reveal->top);
    }
    reveal->step++;
    return false;
}

static void M_DrawStage(
    const ENDING_IMAGES *const images, const ENDING_IMAGE image,
    const bool apply_palette)
{
    Video_AccessPage(1);
    if (apply_palette) {
        M_ApplyImagePalette(images, image);
    }
    M_DrawImage(images, image);
}

static void M_CopyQuarter(
    const int16_t left, const int16_t top, const uint8_t quarter,
    const int16_t source_top, const int16_t rows)
{
    ASSERT(quarter < 4 && left >= 0 && left % 16 == 0 && left <= 320);
    ASSERT(top >= 0 && rows >= 0 && (int32_t)top + rows <= VIDEO_HEIGHT);
    ASSERT(source_top >= 0 && (int32_t)source_top + rows <= 200);
    const int16_t source_left = (int16_t)(quarter % 2 * 320);
    const int16_t source_row = (int16_t)(quarter / 2 * 200 + source_top);
    if (rows != 0) {
        Video_AccessPage(0);
        Video_CopyRect(1, source_left, source_row, 320, rows, left, top);
        const size_t source = (size_t)source_row * VIDEO_WIDTH + source_left;
        const uint16_t last_word =
            (uint16_t)((source + (size_t)(rows - 1) * VIDEO_WIDTH) / 8 + 38);
        for (uint8_t plane = 0; plane < 4; plane++) {
            Draw_ChargerLoadTile(
                plane, Video_ReadPlaneByte(1, plane, last_word));
        }
    }
    Draw_ChargerDisable();
}

// As in retail, the last two lines fall below the cleared rectangle.
static void M_DrawCredits(
    const ENDING_LABELS *const labels, const ENDING_CREDIT section)
{
    ASSERT(
        section >= ENDING_CREDIT_PROGRAM && section <= ENDING_CREDIT_TESTERS);
    Draw_ChargerSetColor(0);
    Draw_BoxFill(g_DrawClip, 416, 192, 639, 271);
    Draw_ChargerDisable();
    for (size_t i = m_CreditSections[section];
         i < m_CreditSections[section + 1]; i++) {
        const FONTS_TEXT *const text = &labels->text[m_CreditLines[i].label];
        M_PutText(
            text, UINT16_MAX, m_CreditLines[i].x, m_CreditLines[i].y, 0x2f);
    }
}

// Skill 77 has its own title.
static void M_DrawVerdictRow(
    const ENDING_LABELS *const labels, const ENDING_TEXT_SCRIPT *const titles,
    const GAIJI *const gaiji, const SESSION *const session, const uint8_t row,
    const uint16_t style)
{
    ASSERT(row <= 8 && row != 7);
    ASSERT(
        session->rank >= DIFFICULTY_EASY
        && session->rank <= DIFFICULTY_LUNATIC);
    ASSERT(session->continues_used <= 3);
    ASSERT(session->start_lives <= 4 && session->start_bombs <= 5);
    ASSERT(titles->count >= 12);
    const ENDING_LABEL label =
        row == 8 ? ENDING_LABEL_COPYRIGHT : ENDING_LABEL_THANK_YOU + row;
    const int16_t top = 96 + row * 32;
    M_PutText(&labels->text[label], UINT16_MAX, row == 0 ? 24 : 64, top, style);
    switch (row) {
    case 1:
        M_Score(gaiji, session->score, top);
        break;

    case 2:
        Draw_Gaiji(
            gaiji, 256, top, (uint8_t)(0xa0 + session->continues_used), 15,
            false);
        break;

    case 3:
        Draw_GaijiString(gaiji, 208, top, 16, labels->ranks[session->rank], 15);
        break;

    case 4:
        Draw_Gaiji(
            gaiji, 256, top, (uint8_t)(0xa1 + session->start_lives), 15, false);
        break;

    case 5:
        Draw_Gaiji(
            gaiji, 256, top, (uint8_t)(0xa0 + session->start_bombs), 15, false);
        break;

    case 6: {
        int16_t skill = session->skill;
        if (skill < 0) {
            skill = 0;
        } else if (skill > 100) {
            skill = 100;
        }
        uint8_t digits[4] = {};
        int16_t value = skill;
        int16_t divisor = 100;
        bool significant = false;
        for (size_t i = 0; i < 3; i++) {
            const int16_t digit = value / divisor;
            significant |= digit != 0;
            digits[i] = significant || i == 2 ? (uint8_t)(0xa0 + digit) : 0xcf;
            value %= divisor;
            divisor /= 10;
        }
        Draw_GaijiString(gaiji, 192, top, 16, digits, 15);
        M_PutText(
            &titles->lines[M_SkillTitle(skill)], UINT16_MAX, 240, top, style);
        break;
    }
    }
}

typedef enum {
    CREDITS_BEGIN,
    CREDITS_MEASURE,
    CREDITS_TITLE,
    CREDITS_MOVE,
    CREDITS_HEADING,
    CREDITS_TEXT,
    CREDITS_PICTURE,
    CREDITS_ROTATION,
    CREDITS_PICTURE_HOLD,
    CREDITS_BLACK_OUT,
    CREDITS_FADE,
    CREDITS_DONE,
} CREDITS_PHASE;

typedef struct {
    const ENDING_ASSETS *assets;
    WAIT wait;
    ENDING_ROTATION rotation;
    ENDING_TEXT text;
    CREDITS_PHASE phase;
    CREDITS_PHASE after_measure;
    int16_t title_top;
    uint8_t image;
    uint8_t title_frame;
} CREDITS;

static const struct {
    uint16_t measure;
    uint8_t speed;
    uint8_t angle;
    uint8_t quarter;
    int8_t color;
    int8_t section;
} m_Pictures[] = {
    { 13, 4, 41, 0, -1, -1 },
    { 17, 252, 41, 2, ENDING_COLOR_CREDITS_1_B, -1 },
    { 21, 4, 41, 3, ENDING_COLOR_CREDITS_1_C, -1 },
    { 25, 252, 41, 0, ENDING_COLOR_CREDITS_2_A, ENDING_CREDIT_GRAPHICS },
    { 29, 8, 233, 1, ENDING_COLOR_CREDITS_2_B, -1 },
    { 33, 248, 233, 2, -1, -1 },
    { 37, 8, 233, 3, ENDING_COLOR_CREDITS_2_B, ENDING_CREDIT_MUSIC },
    { 41, 248, 233, 0, -1, -1 },
    { 45, 12, 41, 1, ENDING_COLOR_CREDITS_3_A, -1 },
    { 49, 244, 41, 2, ENDING_COLOR_CREDITS_3_B, ENDING_CREDIT_TESTERS },
    { 53, 12, 41, 3, ENDING_COLOR_CREDITS_3_C, -1 },
};

static CREDITS m_Credits;

static void M_DelayCredits(const uint16_t frames)
{
    Wait_Delay(&m_Credits.wait, frames);
}

static void M_Measure(
    const uint16_t measure, const CREDITS_PHASE next, const bool active)
{
    m_Credits.after_measure = next;
    m_Credits.phase = CREDITS_MEASURE;
    Wait_Measure(&m_Credits.wait, measure, active);
}

static void M_Title(const int16_t top)
{
    for (uint16_t i = 0; i < 5; i++) {
        Draw_SpriteOpaque(
            &m_Credits.assets->title.entries[m_Credits.title_frame * 5 + i],
            (int16_t)(432 + i * 16), top);
    }
}

static void M_Version(const int16_t top)
{
    const FONTS_TEXT *const version =
        &m_Credits.assets->labels.text[ENDING_LABEL_VERSION];
    Draw_Text(version->glyphs, version->count, 528, top, 0x2f);
}

static void M_StageCredits(const ENDING_IMAGE image, const bool palette)
{
    M_DrawStage(&m_Credits.assets->images, image, palette);
    Video_AccessPage(0);
}

static void M_PictureCredits(void)
{
    const uint8_t image = m_Credits.image;
    if (image == 0) {
        M_StageCredits(ENDING_IMAGE_CREDITS_1, true);
    }
    if (image == 2 || image == 5) {
        M_CopyQuarter(32, 100, m_Pictures[image].quarter, 0, 200);
    }
    if (image == 7) {
        M_ApplyImagePalette(&m_Credits.assets->images, ENDING_IMAGE_CREDITS_3);
    }
    if (m_Pictures[image].section >= 0) {
        M_DrawCredits(
            &m_Credits.assets->labels,
            (ENDING_CREDIT)m_Pictures[image].section);
    }
    if (m_Pictures[image].color >= 0) {
        M_RecolorImage(
            &m_Credits.assets->images, (ENDING_COLOR)m_Pictures[image].color);
    }
    M_BeginRotation(
        &m_Credits.rotation, m_Pictures[image].speed, m_Pictures[image].angle);
}

static void M_InitCredits(void)
{
    memset(&m_Credits, 0, sizeof(m_Credits));
}

static void M_BeginCredits(const ENDING_ASSETS *const assets)
{
    M_InitCredits();
    m_Credits.assets = assets;
    m_Credits.title_top = 184;
}

static bool M_UpdateCredits(
    const INPUT_SAMPLE *const input, const bool music_active,
    const uint16_t measure)
{
    while (true) {
        switch (m_Credits.phase) {
        case CREDITS_BEGIN:
            M_Measure(6, CREDITS_TITLE, music_active);
            return false;

        case CREDITS_MEASURE:
            if (!Wait_Ready(&m_Credits.wait, input, measure)) {
                return false;
            }
            m_Credits.phase = m_Credits.after_measure;
            break;

        case CREDITS_TITLE:
            if (!Wait_Ready(&m_Credits.wait, nullptr, 0)) {
                return false;
            }
            if (m_Credits.title_frame == 11) {
                m_Credits.title_frame = 10;
                M_Version(192);
                M_Measure(8, CREDITS_MOVE, music_active);
                return false;
            }
            M_Title(184);
            m_Credits.title_frame++;
            M_DelayCredits(4);
            return false;

        case CREDITS_MOVE:
            if (!Wait_Ready(&m_Credits.wait, nullptr, 0)) {
                return false;
            }
            if (m_Credits.title_top == 368) {
                M_Measure(9, CREDITS_HEADING, music_active);
                return false;
            }
            Draw_ChargerSetColor(0);
            Draw_BoxFill(
                g_DrawClip, 528, m_Credits.title_top + 4, 591,
                m_Credits.title_top + 19);
            Draw_ChargerDisable();
            M_Title(m_Credits.title_top);
            M_Version(m_Credits.title_top + 8);
            m_Credits.title_top += 4;
            M_DelayCredits(1);
            return false;

        case CREDITS_HEADING:
            M_BeginText(
                &m_Credits.text,
                &m_Credits.assets->labels.text[ENDING_LABEL_CREDITS_TITLE], 432,
                192, 20, 12, 0x2f, false);
            m_Credits.phase = CREDITS_TEXT;
            break;

        case CREDITS_TEXT: {
            if (!Wait_Ready(&m_Credits.wait, nullptr, 0)) {
                return false;
            }
            ENDING_TEXT_EVENT event;
            do {
                event = M_StepText(&m_Credits.text, input);
            } while (event.wait == ENDING_TEXT_INPUT);
            if (event.wait == ENDING_TEXT_DELAY) {
                M_DelayCredits(event.frames);
                return false;
            }
            M_Measure(13, CREDITS_PICTURE, music_active);
            return false;
        }

        case CREDITS_PICTURE:
            M_PictureCredits();
            m_Credits.phase = CREDITS_ROTATION;
            break;

        case CREDITS_ROTATION:
            if (!Wait_Ready(&m_Credits.wait, nullptr, 0)) {
                return false;
            }
            if (!M_StepRotation(&m_Credits.rotation)) {
                M_DelayCredits(1);
                return false;
            }
            M_CopyQuarter(32, 100, m_Pictures[m_Credits.image].quarter, 0, 200);
            M_DelayCredits(4);
            m_Credits.phase = CREDITS_PICTURE_HOLD;
            return false;

        case CREDITS_PICTURE_HOLD:
            if (!Wait_Ready(&m_Credits.wait, nullptr, 0)) {
                return false;
            }
            Palette_SetTone(100);
            if (m_Credits.image == 0) {
                M_DrawCredits(&m_Credits.assets->labels, ENDING_CREDIT_PROGRAM);
            } else if (m_Credits.image == 2 || m_Credits.image == 6) {
                M_StageCredits(
                    m_Credits.image == 2 ? ENDING_IMAGE_CREDITS_2
                                         : ENDING_IMAGE_CREDITS_3,
                    false);
            }
            m_Credits.image++;
            M_Measure(
                m_Credits.image == ARRAY_SIZE(m_Pictures)
                    ? 57
                    : m_Pictures[m_Credits.image].measure,
                m_Credits.image == ARRAY_SIZE(m_Pictures) ? CREDITS_BLACK_OUT
                                                          : CREDITS_PICTURE,
                music_active);
            return false;

        case CREDITS_BLACK_OUT:
            Wait_Fade(&m_Credits.wait, PALETTE_BLACK_OUT, 4);
            m_Credits.phase = CREDITS_FADE;
            return false;

        case CREDITS_FADE:
            if (!Wait_Ready(&m_Credits.wait, nullptr, 0)) {
                return false;
            }
            m_Credits.phase = CREDITS_DONE;
            return true;

        case CREDITS_DONE:
            return true;
        }
    }
}

typedef enum {
    STORY_BEGIN,
    STORY_INTRO_HOLD,
    STORY_INTRO_PICTURE,
    STORY_INTRO_BLACK_OUT,
    STORY_BEFORE_LINE,
    STORY_LINE_BEGIN,
    STORY_LINE,
    STORY_AFTER_LINE,
    STORY_CHANGE_PICTURE,
    STORY_SCROLL,
    STORY_WHITE_OUT,
    STORY_CREDITS_MUSIC,
    STORY_MEASURE_BEGIN,
    STORY_MEASURE,
    STORY_SHIFT,
    STORY_DELAY,
    STORY_FADE,
    STORY_DONE,
} STORY_PHASE;

typedef struct {
    const ENDING_ASSETS *assets;
    WAIT wait;
    ENDING_TEXT text;
    STORY_PHASE phase;
    STORY_PHASE after_wait;
    ENDING_STORY route;
    int16_t left;
    uint8_t shot;
    uint8_t line;
    uint8_t scroll;
} STORY;

static const uint8_t m_BadColors[51] = {
    [6] = 6,  [10] = 6, [14] = 6, [15] = 6, [18] = 6, [19] = 6, [20] = 6,
    [22] = 6, [24] = 6, [27] = 6, [28] = 6, [31] = 6, [34] = 6, [36] = 6,
    [39] = 6, [42] = 6, [44] = 6, [45] = 6, [48] = 6,
};

static const uint8_t m_GoodColors[94] = {
    [14] = 9, [15] = 9, [17] = 9, [20] = 9, [21] = 9, [23] = 9, [24] = 9,
    [26] = 9, [27] = 9, [30] = 9, [31] = 9, [37] = 9, [38] = 9, [48] = 9,
    [49] = 9, [51] = 9, [54] = 9, [56] = 9, [58] = 9, [59] = 9, [60] = 9,
    [61] = 9, [71] = 9, [73] = 9, [76] = 9, [78] = 9, [80] = 9, [82] = 9,
};

static const uint8_t m_FirstBranch[ENDING_STORY_COUNT][3] = {
    { 27, 34, 42 },
    { 27, 48, 71 },
};

static const uint8_t m_LastLine[ENDING_STORY_COUNT][3] = {
    { 33, 41, 50 },
    { 47, 70, 93 },
};

static STORY m_Story;

static void M_DelayStory(const uint16_t frames, const STORY_PHASE next)
{
    Wait_Delay(&m_Story.wait, frames);
    m_Story.after_wait = next;
    m_Story.phase = STORY_DELAY;
}

static void M_FadeStory(
    const PALETTE_FADE_KIND kind, const int16_t speed, const STORY_PHASE next)
{
    Wait_Fade(&m_Story.wait, kind, speed);
    m_Story.after_wait = next;
    m_Story.phase = STORY_FADE;
}

static void M_StoryMusic(const MUSIC_ID song)
{
    Audio_LoadSong(song);
    Audio_StartSong();
}

static void M_StageStory(const ENDING_IMAGE image)
{
    M_DrawStage(&m_Story.assets->images, image, true);
}

static void M_PictureStory(const uint8_t quarter)
{
    M_CopyQuarter(160, 100, quarter, 0, 200);
}

static void M_BeforeLine(void)
{
    const uint8_t line = m_Story.line;
    m_Story.phase = STORY_LINE_BEGIN;
    if (line == 1) {
        if (m_Story.route == ENDING_STORY_GOOD) {
            M_StageStory(ENDING_IMAGE_STORY_3);
        }
        M_PictureStory(m_Story.route == ENDING_STORY_GOOD ? 0 : 1);
        M_FadeStory(PALETTE_BLACK_IN, 1, STORY_LINE_BEGIN);
    } else if (m_Story.route == ENDING_STORY_BAD) {
        if (line == 4) {
            M_PictureStory(2);
        } else if (line == 13) {
            m_Story.phase = STORY_SCROLL;
        } else if (line == 24) {
            M_StageStory(ENDING_IMAGE_STORY_2);
            M_FadeStory(PALETTE_BLACK_OUT, 2, STORY_CHANGE_PICTURE);
        } else if (line == 31) {
            M_PictureStory(1);
        }
    } else {
        if (line == 4 || line == 20) {
            M_PictureStory(1);
        } else if (line == 10 || line == 28 || line == 52 || line == 74) {
            M_PictureStory(2);
        } else if (line == 12 || line == 29 || line == 53 || line == 75) {
            M_PictureStory(3);
        } else if (line == 14) {
            M_RecolorImage(&m_Story.assets->images, ENDING_COLOR_STORY_3);
        } else if (line == 16 || line == 40 || line == 67 || line == 84) {
            M_FadeStory(PALETTE_BLACK_OUT, 2, STORY_CHANGE_PICTURE);
        }
    }
}

static void M_Line(void)
{
    const bool good = m_Story.route == ENDING_STORY_GOOD;
    const uint8_t last = m_LastLine[m_Story.route][m_Story.shot];
    const uint8_t color =
        good ? m_GoodColors[m_Story.line] : m_BadColors[m_Story.line];
    const uint16_t speed = good
        ? (m_Story.line == last || m_Story.line == 69 ? 12 : 6)
        : (m_Story.line == last           ? 9
               : m_Story.line == last - 1 ? 12
                                          : 6);
    const ENDING_TEXT_SCRIPT *const script =
        &m_Story.assets->story[m_Story.route];
    ASSERT(m_Story.line < script->count);
    M_BeginText(
        &m_Story.text, &script->lines[m_Story.line], 144, 332, 44, speed,
        (uint16_t)(0x20 | (color == 0 ? 15 : color)), m_Story.line != last);
    m_Story.phase = STORY_LINE;
}

static void M_AfterLine(void)
{
    const uint8_t previous = m_Story.line;
    if (previous == m_LastLine[m_Story.route][m_Story.shot]) {
        M_DelayStory(30, STORY_WHITE_OUT);
        return;
    }
    m_Story.line = previous == 26 ? m_FirstBranch[m_Story.route][m_Story.shot]
                                  : (uint8_t)(previous + 1);
    m_Story.phase = STORY_BEFORE_LINE;
    if (previous == 0) {
        M_DelayStory(20, STORY_INTRO_BLACK_OUT);
    } else if (m_Story.route == ENDING_STORY_BAD && previous == 11) {
        M_DelayStory(20, STORY_BEFORE_LINE);
    } else if (m_Story.route == ENDING_STORY_GOOD) {
        if (previous == 26) {
            M_DelayStory(10, STORY_BEFORE_LINE);
        } else if (previous == 27 || previous == 51 || previous == 73) {
            M_DelayStory(30, STORY_BEFORE_LINE);
        }
    }
}

static void M_Scroll(void)
{
    Video_AccessPage(0);
    Video_CopyRect(0, 160, 100, 320, 198, 160, 102);
    M_CopyQuarter(160, 100, 3, (int16_t)(198 - m_Story.scroll * 2), 2);
    m_Story.scroll++;
    M_DelayStory(1, STORY_SCROLL);
}

static void M_Shift(void)
{
    ASSERT(g_Video->drawing_page == 0);
    Video_CopyRect(0, m_Story.left, 100, 320, 200, m_Story.left - 4, 100);
    Draw_ChargerSetColor(0);
    Draw_BoxFill(g_DrawClip, m_Story.left + 312, 100, m_Story.left + 319, 299);
    Draw_ChargerDisable();
    m_Story.left -= 4;
    M_DelayStory(1, STORY_SHIFT);
}

static void M_InitStory(void)
{
    memset(&m_Story, 0, sizeof(m_Story));
}

static void M_BeginStory(
    const ENDING_ASSETS *const assets, const SESSION *const session)
{
    ASSERT(session->shot_type < SHOT_TYPE_COUNT);
    M_InitStory();
    m_Story.assets = assets;
    m_Story.route =
        session->continues_used == 0 ? ENDING_STORY_GOOD : ENDING_STORY_BAD;
    m_Story.shot = session->shot_type;
    m_Story.left = 160;
}

static bool M_UpdateStory(
    const INPUT_SAMPLE *const input, const bool music_active,
    const uint16_t measure)
{
    while (true) {
        switch (m_Story.phase) {
        case STORY_BEGIN:
            M_StoryMusic(MUSIC_END1);
            Palette_SetTone(0);
            M_StageStory(ENDING_IMAGE_STORY_1);
            M_FadeStory(PALETTE_BLACK_IN, 2, STORY_INTRO_HOLD);
            break;

        case STORY_INTRO_HOLD:
            M_DelayStory(40, STORY_INTRO_PICTURE);
            break;

        case STORY_INTRO_PICTURE:
            M_PictureStory(0);
            M_Line();
            break;

        case STORY_INTRO_BLACK_OUT:
            M_FadeStory(PALETTE_BLACK_OUT, 1, STORY_BEFORE_LINE);
            break;

        case STORY_BEFORE_LINE:
            M_BeforeLine();
            break;

        case STORY_LINE_BEGIN:
            M_Line();
            break;

        case STORY_LINE: {
            const ENDING_TEXT_EVENT event = M_StepText(&m_Story.text, input);
            if (event.wait == ENDING_TEXT_DELAY) {
                M_DelayStory(event.frames, STORY_LINE);
            } else if (event.wait == ENDING_TEXT_DONE) {
                m_Story.phase = STORY_AFTER_LINE;
            }
            break;
        }

        case STORY_AFTER_LINE:
            M_AfterLine();
            break;

        case STORY_CHANGE_PICTURE:
            if (m_Story.route == ENDING_STORY_BAD) {
                M_PictureStory(
                    m_Story.shot == SHOT_TYPE_MOBILITY ? 0 : m_Story.shot + 1);
            } else {
                M_StageStory(
                    m_Story.line == 16 ? ENDING_IMAGE_STORY_4
                                       : ENDING_IMAGE_STORY_5);
                M_PictureStory(m_Story.line == 16 ? 0 : m_Story.shot);
            }
            M_FadeStory(PALETTE_BLACK_IN, 2, STORY_LINE_BEGIN);
            break;

        case STORY_SCROLL:
            if (m_Story.scroll == 100) {
                m_Story.phase = STORY_LINE_BEGIN;
            } else {
                M_Scroll();
            }
            break;

        case STORY_WHITE_OUT:
            M_FadeStory(PALETTE_WHITE_OUT, 1, STORY_CREDITS_MUSIC);
            break;

        case STORY_CREDITS_MUSIC:
            M_StoryMusic(MUSIC_ENDING);
            M_ClearText();
            M_FadeStory(PALETTE_WHITE_IN, 4, STORY_MEASURE_BEGIN);
            break;

        case STORY_MEASURE_BEGIN:
            Wait_Measure(&m_Story.wait, 5, music_active);
            m_Story.phase = STORY_MEASURE;
            break;

        case STORY_MEASURE:
            if (!Wait_Ready(&m_Story.wait, input, measure)) {
                return false;
            }
            m_Story.phase = STORY_SHIFT;
            break;

        case STORY_SHIFT:
            if (m_Story.left <= 36) {
                m_Story.phase = STORY_DONE;
                return true;
            }
            M_Shift();
            break;

        case STORY_DELAY:
            if (!Wait_Ready(&m_Story.wait, nullptr, 0)) {
                return false;
            }
            m_Story.phase = m_Story.after_wait;
            break;

        case STORY_FADE:
            if (!Wait_Ready(&m_Story.wait, nullptr, 0)) {
                return false;
            }
            m_Story.phase = m_Story.after_wait;
            break;

        case STORY_DONE:
            return true;
        }
    }
}

typedef struct {
    uint8_t row;
    int16_t left;
    uint16_t columns;
    uint16_t hold;
    bool draw;
} VERDICT_ROW_LAYOUT;

typedef enum {
    VERDICT_PREPARE,
    VERDICT_FADE_IN,
    VERDICT_ROW,
    VERDICT_REVEAL,
    VERDICT_NEXT_ROW,
    VERDICT_CONFIRM,
    VERDICT_FADE_OUT,
    VERDICT_DONE,
} VERDICT_PHASE;

typedef struct {
    const ENDING_ASSETS *assets;
    const SESSION *session;
    ENDING_STORY route;
    uint16_t style;
    WAIT wait;
    ENDING_REVEAL reveal;
    VERDICT_PHASE phase;
    uint8_t row;
} VERDICT;

// clang-format off
static const VERDICT_ROW_LAYOUT m_Rows[] = {
    { 0, 24, 21, 200, true },
    { 1, 64, 16, 100, true },
    { 2, 64, 16, 100, true },
    { 3, 64, 16, 100, true },
    { 4, 64, 16, 100, true },
    { 5, 64, 16, 150, true },
    { 6, 64, 6, 120, true },
    { 6, 192, 24, 200, false },
    { 8, 64, 18, 0, true },
};
// clang-format on

static VERDICT m_Verdict;

static void M_DelayVerdict(const uint16_t frames)
{
    Wait_Delay(&m_Verdict.wait, frames);
}

static void M_FadeVerdict(
    const PALETTE_FADE_KIND kind, const int16_t speed,
    const VERDICT_PHASE phase)
{
    Wait_Fade(&m_Verdict.wait, kind, speed);
    m_Verdict.phase = phase;
}

static void M_InitVerdict(void)
{
    memset(&m_Verdict, 0, sizeof(m_Verdict));
}

static void M_BeginVerdict(
    const ENDING_ASSETS *const assets, const SESSION *const session,
    const ENDING_STORY route, const uint16_t style)
{
    ASSERT(route >= ENDING_STORY_BAD && route < ENDING_STORY_COUNT);
    M_InitVerdict();
    m_Verdict.assets = assets;
    m_Verdict.session = session;
    m_Verdict.route = route;
    m_Verdict.style = style;
}

static bool M_UpdateVerdict(const INPUT_SAMPLE *const input)
{
    while (true) {
        switch (m_Verdict.phase) {
        case VERDICT_PREPARE:
            M_DrawStage(&m_Verdict.assets->images, ENDING_IMAGE_VERDICT, true);
            Video_CopyPage(0);
            M_FadeVerdict(PALETTE_BLACK_IN, 4, VERDICT_FADE_IN);
            return false;

        case VERDICT_FADE_IN:
            if (!Wait_Ready(&m_Verdict.wait, nullptr, 0)) {
                return false;
            }
            M_DelayVerdict(100);
            m_Verdict.phase = VERDICT_ROW;
            return false;

        case VERDICT_ROW: {
            if (!Wait_Ready(&m_Verdict.wait, nullptr, 0)) {
                return false;
            }
            ASSERT(m_Verdict.row < ARRAY_SIZE(m_Rows));
            const VERDICT_ROW_LAYOUT *const row = &m_Rows[m_Verdict.row];
            if (row->draw) {
                Video_AccessPage(1);
                M_DrawVerdictRow(
                    &m_Verdict.assets->labels,
                    &m_Verdict.assets->verdict[m_Verdict.route],
                    &m_Verdict.assets->gaiji, m_Verdict.session, row->row,
                    m_Verdict.style);
            }
            M_BeginReveal(
                &m_Verdict.reveal, &m_Verdict.assets->masks, row->left,
                (int16_t)(96 + row->row * 32), row->columns);
            m_Verdict.phase = VERDICT_REVEAL;
            break;
        }

        case VERDICT_REVEAL:
            if (!Wait_Ready(&m_Verdict.wait, nullptr, 0)) {
                return false;
            }
            if (!M_StepReveal(&m_Verdict.reveal)) {
                M_DelayVerdict(10);
                return false;
            }
            if (m_Rows[m_Verdict.row].hold != 0) {
                M_DelayVerdict(m_Rows[m_Verdict.row].hold);
                m_Verdict.phase = VERDICT_NEXT_ROW;
                return false;
            }
            Wait_Key(&m_Verdict.wait, input);
            m_Verdict.phase = VERDICT_CONFIRM;
            return false;

        case VERDICT_NEXT_ROW:
            if (!Wait_Ready(&m_Verdict.wait, nullptr, 0)) {
                return false;
            }
            m_Verdict.row++;
            m_Verdict.phase = VERDICT_ROW;
            break;

        case VERDICT_CONFIRM:
            if (!Wait_Ready(&m_Verdict.wait, input, 0)) {
                return false;
            }
            M_FadeVerdict(PALETTE_BLACK_OUT, 5, VERDICT_FADE_OUT);
            return false;

        case VERDICT_FADE_OUT:
            if (!Wait_Ready(&m_Verdict.wait, nullptr, 0)) {
                return false;
            }
            m_Verdict.phase = VERDICT_DONE;
            return true;

        case VERDICT_DONE:
            return true;
        }
    }
}

typedef enum {
    ENDING_PREPARE,
    ENDING_STORY_SCENE,
    ENDING_CREDITS,
    ENDING_VERDICT,
    ENDING_FINISH_IN,
    ENDING_FINISH_HOLD,
    ENDING_FINISH_KEY,
    ENDING_FINISH_OUT,
    ENDING_DONE,
} ENDING_PHASE;

typedef struct ENDING {
    const ENDING_ASSETS *assets;
    const SESSION *session;
    bool extra_unlocked;
    WAIT wait;
    ENDING_PHASE phase;
    ENDING_STORY route;
} ENDING;

static ENDING m_Ending;

static void M_FadeEnding(const PALETTE_FADE_KIND kind, const int16_t speed)
{
    Wait_Fade(&m_Ending.wait, kind, speed);
}

static void M_FinishEnding(void)
{
    if (m_Ending.session->rank == SESSION_EXTRA_RANK) {
        Palette_SetTone(0);
    }
    M_ApplyImagePalette(&m_Ending.assets->images, ENDING_IMAGE_ALL_CLEAR);
    M_DrawImage(&m_Ending.assets->images, ENDING_IMAGE_ALL_CLEAR);
    M_FadeEnding(PALETTE_BLACK_IN, 2);
    m_Ending.phase = ENDING_FINISH_IN;
}

static void M_Clear(void)
{
    memset(&m_Ending, 0, sizeof(m_Ending));
    M_InitStory();
    M_InitCredits();
    M_InitVerdict();
}

// Starts the ending at stage 127; it unlocks Extra after a clear without
// continues, and the Extra ending needs all normal clears.
static void M_Open(
    const ENDING_ASSETS *const assets, const SESSION *const session,
    const bool extra_unlocked)
{
    ASSERT(session->stage == STAGE_ENDING);
    ASSERT(session->shot_type < SHOT_TYPE_COUNT);
    ASSERT(
        g_DrawClip->left == 0 && g_DrawClip->top == 0
        && g_DrawClip->right == 639 && g_DrawClip->bottom == 399);
    M_Clear();
    m_Ending.assets = assets;
    m_Ending.session = session;
    m_Ending.extra_unlocked = extra_unlocked;
    m_Ending.route =
        session->continues_used == 0 ? ENDING_STORY_GOOD : ENDING_STORY_BAD;
    Palette_Import(assets->title_palette);
    Draw_ChargerDisable();
    Video_SetSplit(400, 0, 0);
    for (uint8_t page = 0; page < 2; page++) {
        Video_AccessPage(page);
        Video_Clear();
    }
    Video_AccessPage(0);
    Video_ShowPage(0);
    Text_Fill(' ', 0xe1);
    Wait_Delay(&m_Ending.wait, 100);
}

// Runs the ending, paced by music progression or counted waits.
static bool M_Run(
    const INPUT_SAMPLE *const input, const bool music_active,
    const uint16_t measure)
{
    while (true) {
        switch (m_Ending.phase) {
        case ENDING_PREPARE:
            if (!Wait_Ready(&m_Ending.wait, nullptr, 0)) {
                return false;
            }
            if (m_Ending.session->rank == SESSION_EXTRA_RANK) {
                if (!m_Ending.extra_unlocked) {
                    m_Ending.phase = ENDING_DONE;
                    return true;
                }
                M_FinishEnding();
                return false;
            }
            M_BeginStory(m_Ending.assets, m_Ending.session);
            m_Ending.phase = ENDING_STORY_SCENE;
            break;

        case ENDING_STORY_SCENE:
            if (!M_UpdateStory(input, music_active, measure)) {
                return false;
            }
            M_BeginCredits(m_Ending.assets);
            m_Ending.phase = ENDING_CREDITS;
            break;

        case ENDING_CREDITS:
            if (!M_UpdateCredits(input, music_active, measure)) {
                return false;
            }
            M_BeginVerdict(
                m_Ending.assets, m_Ending.session, m_Ending.route, 0x2f);
            m_Ending.phase = ENDING_VERDICT;
            break;

        case ENDING_VERDICT:
            if (!M_UpdateVerdict(input)) {
                return false;
            }
            if (m_Ending.extra_unlocked
                && m_Ending.session->continues_used == 0) {
                M_FinishEnding();
                return false;
            }
            Video_Clear();
            m_Ending.phase = ENDING_DONE;
            return true;

        case ENDING_FINISH_IN:
            if (!Wait_Ready(&m_Ending.wait, nullptr, 0)) {
                return false;
            }
            Wait_Delay(&m_Ending.wait, 150);
            m_Ending.phase = ENDING_FINISH_HOLD;
            return false;

        case ENDING_FINISH_HOLD:
            if (!Wait_Ready(&m_Ending.wait, nullptr, 0)) {
                return false;
            }
            const ENDING_IMAGE image =
                m_Ending.session->rank == SESSION_EXTRA_RANK
                ? ENDING_IMAGE_EXTRA_CLEAR
                : ENDING_IMAGE_EXTRA_UNLOCK;
            M_ApplyImagePalette(&m_Ending.assets->images, image);
            M_DrawImage(&m_Ending.assets->images, image);
            Wait_Key(&m_Ending.wait, input);
            m_Ending.phase = ENDING_FINISH_KEY;
            return false;

        case ENDING_FINISH_KEY:
            if (Wait_Ready(&m_Ending.wait, input, 0)) {
                M_FadeEnding(PALETTE_BLACK_OUT, 5);
                m_Ending.phase = ENDING_FINISH_OUT;
            }
            return false;

        case ENDING_FINISH_OUT:
            if (!Wait_Ready(&m_Ending.wait, nullptr, 0)) {
                return false;
            }
            if (m_Ending.session->rank != SESSION_EXTRA_RANK) {
                Video_Clear();
            }
            m_Ending.phase = ENDING_DONE;
            return true;

        case ENDING_DONE:
            return true;
        }
    }
}

static RESULT M_Begin(SCENE)
{
    g_Program.run.ending_program = true;
    Wait_BeginProgram();
    Draw_ClipReset();
    g_Program.display.gaiji = g_Program.assets.ending.gaiji;
    HIGH_SCORE_CLEARS clears;
    Saves_GetClears(&g_Program.run.scores, &clears);
    M_Open(
        &g_Program.assets.ending, &g_Program.run.session,
        clears.extra_unlocked);
    return OK;
}

static void M_Update(void)
{
    const bool music_on = Audio_IsMusicOn();
    if (M_Run(g_Input, music_on, Audio_GetSongMeasure())) {
        Scene_Request(SCENE_SCORE_ENTRY);
    }
}

static RESULT M_LoadText(
    VFS *const files, const char *const path,
    const FONTS_GLYPH_LOADER *const font, const ALLOCATOR *const allocator,
    ENDING_TEXT_SCRIPT *const story, ENDING_TEXT_SCRIPT *const verdict)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    RESULT result = Scripts_LoadEndingStory(&reader, font, allocator, story);
    if (IS_OK(result)) {
        Reader_Seek(&reader, 0);
        READER titles;
        result = Vfs_Open(files, "end3.txt", VFS_STREAM, &titles);
        if (IS_OK(result)) {
            result = Scripts_LoadEndingVerdict(
                &reader, &titles, font, allocator, verdict);
            Reader_Close(&titles);
        }
    }
    Reader_Close(&reader);
    return result;
}

static RESULT M_LoadAll(
    VFS *const files, const FONTS_GLYPH_LOADER *const font,
    const ALLOCATOR *const allocator, ENDING_ASSETS *const out)
{
    MUST(Scripts_LoadEndingLabels(font, allocator, &out->labels));
    MUST(M_LoadRevealMasks(files, &out->masks));
    for (size_t i = 0; i < ENDING_STORY_COUNT; i++) {
        MUST(M_LoadText(
            files, m_StoryPaths[i], font, allocator, &out->story[i],
            &out->verdict[i]));
    }
    MUST(Sprites_LoadEndingTitles(
        files, allocator, &out->title, out->title_palette));
    MUST(Sprites_LoadGaiji(files, VFS_STREAM, &out->gaiji));
    return Pictures_LoadEnding(files, allocator, &out->images);
}

// Loads the ending; a failure leaves out cleared and the allocator group to
// its owner.
static RESULT M_Load(
    VFS *const files, const FONTS_GLYPH_LOADER *const font,
    const ALLOCATOR *const allocator, ENDING_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    const RESULT result = M_LoadAll(files, font, allocator, out);
    if (!IS_OK(result)) {
        memset(out, 0, sizeof(*out));
    }
    return result;
}

static RESULT M_Init(void)
{
    M_Clear();
    const FONTS_GLYPH_LOADER font =
        Fonts_GetGlyphLoader(&g_Program.display.font);
    return M_Load(
        Shell_GetFiles(), &font, Arena_Allocator(&g_Program.assets.arena),
        &g_Program.assets.ending);
}

const SCENE_STRATEGY g_SceneEnding = {
    .init = M_Init,
    .begin = M_Begin,
    .update = M_Update,
};
