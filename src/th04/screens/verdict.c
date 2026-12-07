#include "th04/screens/verdict.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/display/draw.h"
#include "th04/display/palette.h"
#include "th04/display/video.h"
#include "th04/random.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"

#include <string.h>

typedef enum {
    VERDICT_TITLE,
    VERDICT_RANK,
    VERDICT_SCORE,
    VERDICT_MISSES,
    VERDICT_BOMBS,
    VERDICT_COMPLETION,
    VERDICT_ENEMIES,
    VERDICT_ITEMS,
    VERDICT_POINTS,
    VERDICT_GUTS,
    VERDICT_SLOW,
    VERDICT_SKILL,
    VERDICT_TIMES,
    VERDICT_POINT,
    VERDICT_DOT,
    VERDICT_PERCENT,
    VERDICT_UNKNOWN_SCORE,
    VERDICT_UNKNOWN_SKILL,
    VERDICT_TEXT_COUNT,
} VERDICT_TEXT;

typedef enum {
    VERDICT_START,
    VERDICT_FADE_IN,
    VERDICT_COMMENTARY,
    VERDICT_RELEASE_POLL,
    VERDICT_RELEASE_SENSE,
    VERDICT_PRESS_POLL,
    VERDICT_PRESS_SENSE,
    VERDICT_FADE_OUT,
    VERDICT_COMPLETE,
} VERDICT_PHASE;

struct VERDICT_DATA {
    PI_IMAGE picture;
    FONTS_TEXT text[VERDICT_TEXT_COUNT];
    FONTS_TEXT commentary[26];
};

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

static const uint8_t m_Ranks[5][7] = {
    { 0x02, 0x02, 0x02, 0xae, 0xaa, 0xbc, 0xc2 },
    { 0x02, 0xb7, 0xb8, 0xbb, 0xb6, 0xaa, 0xb5 },
    { 0x02, 0x02, 0x02, 0xb1, 0xaa, 0xbb, 0xad },
    { 0xb5, 0xbe, 0xb7, 0xaa, 0xbd, 0xb2, 0xac },
    { 0x02, 0x02, 0xae, 0xc1, 0xbd, 0xbb, 0xaa },
};

static struct {
    const VERDICT_ASSETS *assets;
    SESSION *session;
    const TEXT_GLYPH *gaiji;
    WAIT_CLOCK *clock;
    INPUT_FRAME *input;
    WAIT wait;
    PALETTE_FADE fade;
    uint32_t skill;
    uint32_t cap;
    uint8_t rank;
    uint8_t line;
    VERDICT_PHASE phase;
} m_Verdict;

static void M_Text(
    const VERDICT_TEXT text, const int16_t left, const int16_t top,
    const uint8_t color)
{
    const FONTS_TEXT *const loaded = &m_Verdict.assets->data->text[text];
    Draw_Text(loaded->glyphs, loaded->count, left, top, color, 2, 16);
}

static void M_Gaiji(
    const uint8_t *const bytes, const size_t size, const int16_t left,
    const int16_t top)
{
    size_t count = 0;
    while (count < size && bytes[count] != 0) {
        count++;
    }
    Draw_Gaiji(m_Verdict.gaiji, bytes, count, left, top, 16, 14);
}

static void M_Number(
    const int16_t left, const int16_t top, const uint16_t number,
    const bool fixed)
{
    const uint16_t hundreds = number / 100;
    const uint16_t tens = number % 100 / 10;
    const uint8_t bytes[3] = {
        fixed || hundreds == 0 ? 2 : (uint8_t)(0xa0 + hundreds),
        !fixed && hundreds == 0 && tens == 0 ? 2 : (uint8_t)(0xa0 + tens),
        (uint8_t)(0xa0 + number % 10),
    };
    M_Gaiji(bytes, sizeof(bytes), left, top);
}

static void M_Fraction(
    const int16_t left, const int16_t top, const uint32_t number)
{
    M_Number(left, top, (uint16_t)(number / 10000u), false);
    M_Number(left + 48, top, (uint16_t)(number % 10000u / 100u), true);
    M_Text(VERDICT_DOT, left + 48, top, 14);
}

static void M_Percentage(
    const int16_t top, const uint16_t total, const uint16_t share)
{
    uint32_t fraction = total != 0 ? 1000000u : 0;
    if (total != share) {
        fraction = total != 0 ? fraction / total : 0;
        fraction *= share;
    }
    m_Verdict.skill += fraction;
    M_Fraction(192, top, fraction);
    M_Text(VERDICT_PERCENT, 288, top, 14);
}

static uint32_t M_SignedDivide(const uint32_t value, const uint32_t denominator)
{
    const int64_t signed_value = value < UINT32_C(0x80000000)
        ? (int64_t)value
        : (int64_t)value - INT64_C(0x100000000);
    return (uint32_t)(signed_value / denominator);
}

static void M_Bonus(void)
{
    SESSION *const session = m_Verdict.session;
    const RUN_STATISTICS *const statistics = &session->statistics;
    Session_BeginVerdict(session);
    uint32_t bonus = (6u - session->credit_lives) * 500u;
    if (session->credit_bombs == 0) {
        bonus += 2500;
    } else if (session->credit_bombs == 1) {
        bonus += 1500;
    }
    if (session->options.turbo) {
        bonus += 2000;
    }
    bonus += (uint16_t)(session->graze * 2u);
    uint32_t recovered = 1000000u;
    if (statistics->items_spawned != statistics->items_collected) {
        recovered = statistics->items_spawned != 0
            ? recovered / statistics->items_spawned
            : 0;
        recovered *= statistics->items_collected;
    }
    const uint32_t penalty = (1000000u - recovered) / 100u;
    if (penalty != 0) {
        bonus += Random_Next() % penalty;
    }
    bonus *= 100u;
    if (bonus > 1000000u) {
        bonus = 1000000u;
    }
    m_Verdict.skill += bonus;
    M_Fraction(192, 264, bonus);
    M_Text(VERDICT_PERCENT, 288, 264, 14);
}

static void M_Skill(void)
{
    const SESSION *const session = m_Verdict.session;
    m_Verdict.skill = M_SignedDivide(m_Verdict.skill, 5);
    if (session->score[7] >= 9) {
        m_Verdict.skill += 600000;
    } else {
        m_Verdict.skill += (uint32_t)session->score[6] * 10000u;
        if (session->score[7] > 3) {
            m_Verdict.skill += (uint32_t)(session->score[7] - 3) * 100000u;
        }
    }
    switch (m_Verdict.rank) {
    case 0:
        m_Verdict.skill -= 50000;
        m_Verdict.cap = 800000;
        break;
    case 1:
        m_Verdict.cap = 1000000;
        break;
    case 2:
        m_Verdict.skill += 150000;
        m_Verdict.cap = 1200000;
        break;
    case 3:
        m_Verdict.skill += 300000;
        m_Verdict.cap = 1400000;
        break;
    case 4:
        m_Verdict.skill += 450000;
        m_Verdict.cap = 1500000;
        break;
    }
    switch (session->credit_lives) {
    case 1:
        m_Verdict.skill += 50000;
        m_Verdict.cap += 100000;
        break;
    case 2:
        m_Verdict.skill += 25000;
        m_Verdict.cap += 50000;
        break;
    case 4:
        m_Verdict.cap -= 25000;
        break;
    case 5:
        m_Verdict.cap -= 50000;
        break;
    case 6:
        m_Verdict.cap -= 75000;
        break;
    }
    if (session->credit_bombs == 0) {
        m_Verdict.skill += 50000;
        m_Verdict.cap += 100000;
    } else if (session->credit_bombs == 1) {
        m_Verdict.skill += 20000;
        m_Verdict.cap += 50000;
    }
    if (!session->options.turbo) {
        m_Verdict.skill -= 100000;
    }
    m_Verdict.skill -=
        session->misses >= 15 ? 300000 : (uint32_t)session->misses * 20000u;
    m_Verdict.skill -= session->bombs_used >= 30
        ? 90000
        : (uint32_t)session->bombs_used * 3000u;
    if (session->end_sequence < END_SEQUENCE_EXTRA) {
        if (m_Verdict.rank != 4) {
            m_Verdict.skill = M_SignedDivide(m_Verdict.skill, 2);
        } else {
            m_Verdict.skill -= 200000;
        }
    } else if (session->end_sequence == END_SEQUENCE_BAD) {
        m_Verdict.cap -= 100000;
    }
    if (m_Verdict.skill >= UINT32_C(0x80000000)) {
        m_Verdict.skill = 0;
    } else if (m_Verdict.skill > m_Verdict.cap) {
        m_Verdict.skill = m_Verdict.cap;
    }
}

static bool M_Draw(void)
{
    SESSION *const session = m_Verdict.session;
    const RUN_STATISTICS *const statistics = &session->statistics;
    Video_AccessPage(0);
    Video_ShowPage(0);
    for (VERDICT_TEXT i = VERDICT_TITLE; i <= VERDICT_SKILL; i++) {
        M_Text(i, 16, i == VERDICT_SKILL ? 336 : 48 + i * 24, 15);
    }
    const bool extra = session->stage == STAGE_EXTRA;
    m_Verdict.rank = extra ? 4 : (uint8_t)session->options.rank;
    M_Gaiji(m_Ranks[m_Verdict.rank], 7, 176, 72);
    uint8_t score[8];
    uint8_t seen = 0;
    for (size_t i = 0; i < 8; i++) {
        const uint8_t digit = session->score[7 - i];
        seen |= digit;
        score[i] = seen != 0 ? (uint8_t)(0xa0 + digit) : 2;
    }
    M_Gaiji(score, sizeof(score), 160, 96);
    M_Text(VERDICT_POINT, 288, 96, 14);
    M_Number(240, 120, session->misses, false);
    M_Number(240, 144, session->bombs_used, false);
    M_Text(VERDICT_TIMES, 288, 120, 14);
    M_Text(VERDICT_TIMES, 288, 144, 14);
    if ((!extra && session->end_sequence == END_SEQUENCE_GOOD)
        || (extra && session->end_sequence == END_SEQUENCE_EXTRA)) {
        Session_CompleteVerdict(session, extra ? 12000 : 44000);
    }
    M_Percentage(168, extra ? 12000 : 44000, statistics->stage_frames);
    M_Percentage(192, statistics->enemies_gone, statistics->enemies_killed);
    M_Percentage(216, statistics->items_spawned, statistics->items_collected);
    M_Percentage(
        240, statistics->point_items_collected,
        statistics->max_point_items_collected);
    M_Bonus();
    M_Percentage(
        288, (uint16_t)(statistics->frames / 10u),
        (uint16_t)(statistics->slow_frames / 10u));
    M_Skill();
    if ((statistics->frames >> 1) > statistics->slow_frames) {
        M_Fraction(192, 336, m_Verdict.skill);
        M_Text(VERDICT_POINT, 288, 336, 14);
        if (m_Verdict.skill == 0) {
            m_Verdict.line = 25;
        } else if (m_Verdict.skill < 1050000) {
            m_Verdict.line = (uint8_t)(24 - m_Verdict.skill / 50000u);
        } else if (m_Verdict.skill < 1200000) {
            m_Verdict.line = 3;
        } else if (m_Verdict.skill < 1350000) {
            m_Verdict.line = 2;
        } else if (m_Verdict.skill < 1500000) {
            m_Verdict.line = 1;
        }
        return true;
    }
    M_Text(VERDICT_UNKNOWN_SCORE, 192, 336, 14);
    M_Text(VERDICT_UNKNOWN_SKILL, 64, 360, 15);
    return false;
}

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

RESULT Verdict_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, VERDICT_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    const RESULT result = M_Load(files, font, allocator, out);
    if (!IS_OK(result)) {
        Verdict_Free(out, allocator);
    }
    return result;
}

void Verdict_Free(
    VERDICT_ASSETS *const assets, const ALLOCATOR *const allocator)
{
    ASSERT(m_Verdict.assets != assets);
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

void Verdict_Begin(
    const VERDICT_ASSETS *const assets, SESSION *const session,
    const TEXT_GLYPH gaiji[256], WAIT_CLOCK *const clock,
    INPUT_FRAME *const input)
{
    ASSERT(m_Verdict.assets == nullptr && assets->data != nullptr);
    ASSERT(session->program == PROGRAM_ENDING);
    memset(&m_Verdict, 0, sizeof(m_Verdict));
    m_Verdict.assets = assets;
    m_Verdict.session = session;
    m_Verdict.gaiji = gaiji;
    m_Verdict.clock = clock;
    m_Verdict.input = input;
}

bool Verdict_Update(const INPUT_SAMPLE *const sample)
{
    ASSERT(m_Verdict.assets != nullptr);
    while (true) {
        if (!Wait_IsReady(&m_Verdict.wait, m_Verdict.clock)) {
            return false;
        }
        m_Verdict.wait.kind = WAIT_READY;
        switch (m_Verdict.phase) {
        case VERDICT_START:
            Palette_SetTone(0);
            Video_AccessPage(1);
            Palette_Import(m_Verdict.assets->data->picture.palette);
            Palette_Show();
            Draw_Picture(&m_Verdict.assets->data->picture, 0, 0, UINT16_MAX);
            Video_CopyPage(0);
            Palette_BeginFade(
                &m_Verdict.fade, m_Verdict.clock, PALETTE_BLACK_IN, 4);
            m_Verdict.phase = VERDICT_FADE_IN;
            break;
        case VERDICT_FADE_IN:
            if (!Palette_UpdateFade(&m_Verdict.fade, m_Verdict.clock)) {
                return false;
            }
            if (M_Draw()) {
                Wait_Delay(&m_Verdict.wait, m_Verdict.clock, 64);
                m_Verdict.phase = VERDICT_COMMENTARY;
                return false;
            }
            m_Verdict.phase = VERDICT_RELEASE_POLL;
            break;
        case VERDICT_COMMENTARY: {
            const FONTS_TEXT *const text =
                &m_Verdict.assets->data->commentary[m_Verdict.line];
            Draw_Text(text->glyphs, text->count, 64, 360, 15, 2, 16);
            m_Verdict.phase = VERDICT_RELEASE_POLL;
            break;
        }
        case VERDICT_RELEASE_POLL:
        case VERDICT_PRESS_POLL:
            Input_Reset(m_Verdict.input, sample);
            m_Verdict.phase = m_Verdict.phase == VERDICT_RELEASE_POLL
                ? VERDICT_RELEASE_SENSE
                : VERDICT_PRESS_SENSE;
            Wait_Delay(&m_Verdict.wait, m_Verdict.clock, 1);
            return false;
        case VERDICT_RELEASE_SENSE:
            Input_Accumulate(m_Verdict.input, sample);
            m_Verdict.phase = m_Verdict.input->actions == 0
                ? VERDICT_PRESS_POLL
                : VERDICT_RELEASE_POLL;
            break;
        case VERDICT_PRESS_SENSE:
            Input_Accumulate(m_Verdict.input, sample);
            if (m_Verdict.input->actions == 0) {
                m_Verdict.phase = VERDICT_PRESS_POLL;
            } else {
                Palette_BeginFade(
                    &m_Verdict.fade, m_Verdict.clock, PALETTE_BLACK_OUT, 2);
                m_Verdict.phase = VERDICT_FADE_OUT;
            }
            break;
        case VERDICT_FADE_OUT:
            if (!Palette_UpdateFade(&m_Verdict.fade, m_Verdict.clock)) {
                return false;
            }
            m_Verdict.phase = VERDICT_COMPLETE;
            break;
        case VERDICT_COMPLETE:
            return true;
        }
    }
}

void Verdict_End(void)
{
    memset(&m_Verdict, 0, sizeof(m_Verdict));
}
