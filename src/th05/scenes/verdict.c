#include "th05/scenes/verdict.h"

#include "th05/assets/state.h"
#include "th05/audio.h"
#include "th05/display/draw.h"
#include "th05/display/fade.h"
#include "th05/display/video.h"
#include "th05/input.h"
#include "th05/session.h"
#include "th05/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <string.h>

#define VERDICT_LEFT 336
#define VERDICT_TOP 48
#define VERDICT_COLOR 2
#define VERDICT_COMMENT_COLOR 6
#define VERDICT_EMPTY 0x02
#define VERDICT_ZERO 0xa0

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

static const uint8_t m_Ranks[5][7] = {
    { 0x02, 0x02, 0x02, 0xae, 0xaa, 0xbc, 0xc2 },
    { 0x02, 0xb7, 0xb8, 0xbb, 0xb6, 0xaa, 0xb5 },
    { 0x02, 0x02, 0x02, 0xb1, 0xaa, 0xbb, 0xad },
    { 0xb5, 0xbe, 0xb7, 0xaa, 0xbd, 0xb2, 0xac },
    { 0x02, 0x02, 0xae, 0xc1, 0xbd, 0xbb, 0xaa },
};

static struct {
    const VERDICT_ASSETS *assets;
    const TEXT_GLYPH *gaiji;
    WAIT wait;
    FADE fade;
    uint32_t skill;
    uint32_t quarter;
    uint8_t rank;
    uint8_t comments[2];
    bool rated;
    VERDICT_PHASE phase;
} m_Verdict;

static void M_Text(
    const FONTS_TEXT *const text, const int16_t left, const int16_t top,
    const uint8_t color)
{
    Draw_Text(
        text->glyphs, (size_t)text->count, left, top, color, 2, 16,
        g_Session->options.fix_bold_text);
}

static void M_Label(
    const VERDICT_TEXT text, const int16_t left, const int16_t top)
{
    M_Text(&m_Verdict.assets->data->text[text], left, top, VERDICT_COLOR);
}

static void M_Gaiji(
    const uint8_t *const bytes, const size_t count, const int16_t left,
    const int16_t top)
{
    Draw_GaijiString(
        m_Verdict.gaiji, left, top, 16, bytes, count, VERDICT_COLOR);
}

// Puts up to three digits; fixed puts exactly two, with a leading zero.
static void M_Number(
    const int16_t left, const int16_t top, const uint16_t number,
    const bool fixed)
{
    const uint16_t hundreds = number / 100;
    const uint16_t tens = number % 100 / 10;
    const bool hundreds_seen = !fixed && hundreds != 0;
    const bool tens_seen = hundreds_seen || tens != 0 || fixed;
    const uint8_t bytes[3] = {
        hundreds_seen ? (uint8_t)(VERDICT_ZERO + hundreds) : VERDICT_EMPTY,
        tens_seen ? (uint8_t)(VERDICT_ZERO + tens) : VERDICT_EMPTY,
        (uint8_t)(VERDICT_ZERO + number % 10),
    };
    M_Gaiji(bytes, sizeof(bytes), left, top);
}

static void M_Fraction(
    const int16_t left, const int16_t top, const uint32_t number)
{
    M_Number(left, top, (uint16_t)(number / 10000u), false);
    M_Number(left + 48, top, (uint16_t)(number % 10000u / 100u), true);
    M_Label(VERDICT_DOT, left + 48, top);
}

// Puts a score as nine gaiji, its continues digit's tens first, then 点.
static void M_Score(
    const int16_t left, const int16_t top, const uint8_t *const score)
{
    uint8_t bytes[9];
    uint8_t seen = 0;
    bytes[0] = VERDICT_EMPTY;
    if (score[7] >= 10) {
        bytes[0] = (uint8_t)(VERDICT_ZERO + score[7] / 10);
        seen = 1;
    }
    for (size_t i = 1; i <= 8; i++) {
        const uint8_t digit = score[8 - i] % 10;
        seen |= digit;
        const bool shown = seen != 0 || i == 8;
        bytes[i] = shown ? (uint8_t)(VERDICT_ZERO + digit) : VERDICT_EMPTY;
    }
    M_Gaiji(bytes, sizeof(bytes), left, top);
    M_Label(VERDICT_POINT, left + 144, top);
}

static uint32_t M_SignedDivide(const uint32_t value, const uint32_t denominator)
{
    const int64_t signed_value = value < UINT32_C(0x80000000)
        ? (int64_t)value
        : (int64_t)value - INT64_C(0x100000000);
    return (uint32_t)(signed_value / denominator);
}

// Adds share/total as a fraction of a million to the skill, or subtracts
// it, and puts it as a percentage in row top.
static uint32_t M_Percentage(
    const int16_t top, const uint16_t total, const uint16_t share,
    const bool subtract)
{
    uint32_t fraction = total != 0 ? 1000000u : 0;
    if (total != share) {
        fraction = total != 0 ? fraction / total : 0;
        fraction *= share;
    }
    m_Verdict.skill =
        subtract ? m_Verdict.skill - fraction : m_Verdict.skill + fraction;
    M_Fraction(VERDICT_LEFT + 176, top, fraction);
    M_Label(VERDICT_PERCENT, VERDICT_LEFT + 272, top);
    return fraction;
}

static void M_Bonus(void)
{
    const SESSION *const session = g_Session;
    int32_t bonus = (6 - session->credit_lives) * 500;
    if (session->credit_bombs == 0) {
        bonus += 2500;
    } else if (session->credit_bombs == 1) {
        bonus += 1500;
    } else if (session->credit_bombs == 2) {
        bonus += 1000;
    }
    if (session->options.turbo) {
        bonus += 2000;
    }
    bonus += (uint16_t)(session->graze * 3u);
    bonus += (session->misses - session->bombs_used) * 200;
    if (bonus < 0) {
        bonus = 0;
    } else if (bonus > 10000) {
        bonus = 10000;
    }
    bonus *= 100;
    m_Verdict.skill += (uint32_t)bonus;
    const int16_t top = VERDICT_TOP + 216;
    M_Fraction(VERDICT_LEFT + 176, top, (uint32_t)bonus);
    M_Label(VERDICT_PERCENT, VERDICT_LEFT + 272, top);
}

static void M_Skill(void)
{
    const SESSION *const session = g_Session;
    uint32_t skill = M_SignedDivide(m_Verdict.skill, 12) + m_Verdict.quarter;
    uint32_t cap = 0;
    if (session->high_score[7] >= 10) {
        skill += 500000;
    } else {
        skill += (uint32_t)session->high_score[6] * 5000u;
        skill += (uint32_t)session->high_score[7] * 50000u;
    }
    switch (m_Verdict.rank) {
    case 0:
        skill -= 50000;
        cap = 800000;
        break;
    case 1:
        cap = 1000000;
        break;
    case 2:
        skill = M_SignedDivide(skill * 5, 4) + 150000;
        cap = 1200000;
        break;
    case 3:
        skill = M_SignedDivide(skill * 3, 2) + 300000;
        cap = 1400000;
        break;
    default:
        skill = M_SignedDivide(skill * 3, 2) + 250000;
        cap = 2000000;
        break;
    }
    switch (session->credit_lives) {
    case 1:
        skill += 50000;
        cap += 100000;
        break;
    case 2:
        skill += 25000;
        cap += 50000;
        break;
    case 4:
        cap -= 25000;
        break;
    case 5:
        cap -= 50000;
        break;
    case 6:
        cap -= 75000;
        break;
    }
    if (session->credit_bombs == 0) {
        skill += 50000;
        cap += 100000;
    } else if (session->credit_bombs == 1) {
        skill += 30000;
        cap += 50000;
    } else if (session->credit_bombs == 2) {
        skill += 20000;
        cap += 25000;
    }
    if (!session->options.turbo) {
        skill -= 200000;
        cap -= 100000;
    }
    skill -=
        session->misses >= 10 ? 300000 : (uint32_t)session->misses * 30000u;
    const uint32_t bombs = session->bombs_used;
    skill -= bombs >= 15 ? 225000 : bombs * 15000u;
    if (session->end_sequence < END_SEQUENCE_EXTRA) {
        skill = M_SignedDivide(skill * 7, 8);
    }
    if (skill >= UINT32_C(0x80000000)) {
        skill = 0;
    } else if (skill > cap) {
        skill = cap;
    }
    m_Verdict.skill = skill;
}

// The second comment line: how the run went.
static uint8_t M_CommentId(void)
{
    const SESSION *const session = g_Session;
    const END_SEQUENCE sequence = session->end_sequence;
    if (sequence == END_SEQUENCE_GOOD || sequence == END_SEQUENCE_EXTRA) {
        if (session->options.rank == 0) {
            return 4;
        }
        if (session->score[7] <= 7) {
            return 1;
        }
        return session->misses >= 6 ? 7 : 0;
    }
    if (sequence == END_SEQUENCE_BAD) {
        return 2;
    }
    if (session->bombs_used <= session->misses * 2) {
        return 5;
    }
    const uint16_t points = session->statistics.point_items_collected;
    return session->stage >= 4 && points <= 350 ? 6 : 3;
}

// The first comment line: the skill's rating.
static uint8_t M_RatingId(void)
{
    const uint32_t skill = m_Verdict.skill;
    if (skill >= 1500000) {
        return 0;
    }
    if (skill == 0) {
        return 25;
    }
    if (skill < 1050000) {
        return (uint8_t)(24 - skill / 50000u);
    }
    if (skill < 1200000) {
        return 3;
    }
    return skill < 1350000 ? 2 : 1;
}

static void M_Draw(void)
{
    const SESSION *const session = g_Session;
    const RUN_STATISTICS *const statistics = &session->statistics;
    const int16_t left = VERDICT_LEFT;
    const int16_t top = VERDICT_TOP;
    m_Verdict.skill = 0;
    for (VERDICT_TEXT i = VERDICT_TITLE; i <= VERDICT_SKILL; i++) {
        M_Label(i, left, i == VERDICT_SKILL ? top + 272 : top + i * 24);
    }
    const bool extra = session->stage == STAGE_EXTRA;
    m_Verdict.rank = extra ? 4 : (uint8_t)session->options.rank;
    M_Gaiji(m_Ranks[m_Verdict.rank], 7, left + 160, top + 24);
    M_Score(left + 128, top + 48, session->score);
    M_Number(left + 224, top + 72, session->misses, false);
    M_Number(left + 224, top + 96, session->bombs_used, false);
    M_Label(VERDICT_TIMES, left + 272, top + 72);
    M_Label(VERDICT_TIMES, left + 272, top + 96);
    const uint16_t completion = extra ? 12800 : 46000;
    const END_SEQUENCE sequence = session->end_sequence;
    const bool cleared =
        extra ? sequence == END_SEQUENCE_EXTRA : sequence >= END_SEQUENCE_BAD;
    if (cleared) {
        Session_CompleteVerdict(completion);
    }
    const uint32_t stage =
        M_Percentage(top + 120, completion, statistics->stage_frames, false);
    m_Verdict.quarter = stage / 4;
    M_Percentage(
        top + 144, statistics->enemies_gone, statistics->enemies_killed, false);
    M_Percentage(
        top + 168, statistics->items_spawned, statistics->items_collected,
        false);
    M_Percentage(
        top + 192, statistics->point_items_collected,
        statistics->max_point_items_collected, false);
    M_Bonus();
    const uint16_t frames = (uint16_t)(statistics->frames / 10u);
    const uint16_t slow = (uint16_t)(statistics->slow_frames / 10u);
    M_Percentage(top + 240, frames, slow, true);
    M_Skill();
    m_Verdict.rated = (statistics->frames >> 1) > statistics->slow_frames;
    if (m_Verdict.rated) {
        M_Fraction(left + 176, top + 272, m_Verdict.skill);
        M_Label(VERDICT_POINT, left + 272, top + 272);
        m_Verdict.comments[0] = M_RatingId();
        m_Verdict.comments[1] = (uint8_t)(26 + M_CommentId());
        return;
    }
    M_Label(VERDICT_UNKNOWN_SCORE, left + 176, top + 272);
    const FONTS_TEXT *const warning =
        &m_Verdict.assets->data->text[VERDICT_UNKNOWN_SKILL];
    M_Text(warning, left + 48, top + 296, VERDICT_COMMENT_COLOR);
}

static void M_Comments(void)
{
    if (!m_Verdict.rated) {
        return;
    }
    const VERDICT_DATA *const data = m_Verdict.assets->data;
    for (size_t i = 0; i < 2; i++) {
        const FONTS_TEXT *const text = &data->commentary[m_Verdict.comments[i]];
        const int16_t top = (int16_t)(VERDICT_TOP + 296 + i * 16);
        M_Text(text, VERDICT_LEFT + 48, top, VERDICT_COMMENT_COLOR);
    }
}

// Drains ready work through the next original wait; returns completion.
static bool M_Update(const INPUT_SAMPLE *const sample)
{
    while (true) {
        if (!Wait_Ready(&m_Verdict.wait)) {
            return false;
        }
        m_Verdict.wait.kind = WAIT_READY;
        switch (m_Verdict.phase) {
        case VERDICT_START:
            Palette_SetTone(0);
            Video_AccessPage(1);
            Palette_Import(m_Verdict.assets->data->picture.palette);
            Palette_Show();
            Draw_Picture(&m_Verdict.assets->data->picture, 0, 0);
            Video_CopyPage(0);
            Fade_Begin(&m_Verdict.fade, PALETTE_FADE_FROM_BLACK, 4);
            m_Verdict.phase = VERDICT_FADE_IN;
            break;
        case VERDICT_FADE_IN:
            if (!Fade_Update(&m_Verdict.fade)) {
                return false;
            }
            Video_AccessPage(0);
            Video_ShowPage(0);
            M_Draw();
            Wait_Delay(&m_Verdict.wait, 64);
            m_Verdict.phase = VERDICT_COMMENTARY;
            return false;
        case VERDICT_COMMENTARY:
            M_Comments();
            m_Verdict.phase = VERDICT_RELEASE_POLL;
            break;
        case VERDICT_RELEASE_POLL:
        case VERDICT_PRESS_POLL:
            Input_KeepSample(sample);
            m_Verdict.phase = m_Verdict.phase == VERDICT_RELEASE_POLL
                ? VERDICT_RELEASE_SENSE
                : VERDICT_PRESS_SENSE;
            Wait_Delay(&m_Verdict.wait, 1);
            return false;
        case VERDICT_RELEASE_SENSE:
            Input_Accumulate(sample);
            m_Verdict.phase = g_Input->actions == 0 //
                ? VERDICT_PRESS_POLL
                : VERDICT_RELEASE_POLL;
            break;
        case VERDICT_PRESS_SENSE:
            Input_Accumulate(sample);
            if (g_Input->actions == 0) {
                m_Verdict.phase = VERDICT_PRESS_POLL;
            } else {
                Fade_Begin(&m_Verdict.fade, PALETTE_FADE_TO_BLACK, 2);
                m_Verdict.phase = VERDICT_FADE_OUT;
            }
            break;
        case VERDICT_FADE_OUT:
            if (!Fade_Update(&m_Verdict.fade)) {
                return false;
            }
            m_Verdict.phase = VERDICT_COMPLETE;
            break;
        case VERDICT_COMPLETE:
            return true;
        }
    }
}

static void M_SceneUpdate(void)
{
    if (m_Verdict.phase == VERDICT_COMPLETE || !M_Update(g_InputSample)) {
        return;
    }
    if (g_Session->end_sequence == END_SEQUENCE_EXTRA) {
        Scene_Notify(SCENE_EVENT_ENTER_SCORE);
    } else {
        Audio_FadeSong(4);
        Scene_Notify(SCENE_EVENT_DONE);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    ASSERT(g_Assets->verdict.data != nullptr);
    memset(&m_Verdict, 0, sizeof(m_Verdict));
    m_Verdict.assets = &g_Assets->verdict;
    m_Verdict.gaiji = g_Assets->opening.gaiji;
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    memset(&m_Verdict, 0, sizeof(m_Verdict));
}

const SCENE_STRATEGY g_SceneVerdict = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
