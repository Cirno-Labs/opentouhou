#include "th05/verdict.h"

#include "th05/assets/state.h"
#include "th05/display/draw.h"
#include "th05/session.h"

#include "pc98/zun/random.h"

// The rating follows th04's with th05's weights: completion counts four
// times as much as each other share, the high score, rank, credits, turbo,
// misses and bombs move the skill and its cap, and a game over keeps 7/8.

#define VERDICT_EMPTY 0x02
#define VERDICT_ZERO 0xa0

static const uint8_t m_Ranks[5][7] = {
    { 0x02, 0x02, 0x02, 0xae, 0xaa, 0xbc, 0xc2 },
    { 0x02, 0xb7, 0xb8, 0xbb, 0xb6, 0xaa, 0xb5 },
    { 0x02, 0x02, 0x02, 0xb1, 0xaa, 0xbb, 0xad },
    { 0xb5, 0xbe, 0xb7, 0xaa, 0xbd, 0xb2, 0xac },
    { 0x02, 0x02, 0xae, 0xc1, 0xbd, 0xbb, 0xaa },
};

static struct {
    VERDICT_LAYOUT layout;
    uint32_t skill;
    uint32_t quarter;
    uint8_t rank;
    uint8_t comments[2];
    bool rated;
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
    const FONTS_TEXT *const label = &g_Assets->verdict.data->text[text];
    M_Text(label, left, top, m_Verdict.layout.color);
}

static void M_Gaiji(
    const uint8_t *const bytes, const size_t count, const int16_t left,
    const int16_t top)
{
    Draw_GaijiString(
        g_Assets->opening.gaiji, left, top, 16, bytes, count,
        m_Verdict.layout.color);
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
    const int16_t left = m_Verdict.layout.left;
    M_Fraction(left + 176, top, fraction);
    M_Label(VERDICT_PERCENT, left + 272, top);
    return fraction;
}

static void M_Bonus(void)
{
    const SESSION *const session = g_Session;
    Random_Seed(session->seed);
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
    const int16_t left = m_Verdict.layout.left;
    const int16_t top = m_Verdict.layout.top + 216;
    M_Fraction(left + 176, top, (uint32_t)bonus);
    M_Label(VERDICT_PERCENT, left + 272, top);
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

void Verdict_Draw(const VERDICT_LAYOUT *const layout)
{
    m_Verdict.layout = *layout;
    const SESSION *const session = g_Session;
    const RUN_STATISTICS *const statistics = &session->statistics;
    const int16_t left = layout->left;
    const int16_t top = layout->top;
    m_Verdict.skill = 0;
    for (VERDICT_TEXT i = VERDICT_TITLE; i <= VERDICT_SKILL; i++) {
        const int16_t row = i == VERDICT_SKILL ? 272 : (int16_t)(i * 24);
        M_Label(i, left, top + row);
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
        &g_Assets->verdict.data->text[VERDICT_UNKNOWN_SKILL];
    M_Text(warning, left + 48, top + 296, layout->comment_color);
}

void Verdict_DrawComments(void)
{
    if (!m_Verdict.rated) {
        return;
    }
    const VERDICT_DATA *const data = g_Assets->verdict.data;
    const VERDICT_LAYOUT *const layout = &m_Verdict.layout;
    for (size_t i = 0; i < 2; i++) {
        const FONTS_TEXT *const text = &data->commentary[m_Verdict.comments[i]];
        const int16_t top = (int16_t)(layout->top + 296 + i * 16);
        M_Text(text, layout->left + 48, top, layout->comment_color);
    }
}

void Verdict_DrawStageScores(const VERDICT_LAYOUT *const layout)
{
    m_Verdict.layout = *layout;
    const int16_t left = layout->left;
    const int16_t top = layout->top;
    for (size_t i = 0; i < SESSION_STAGE_SCORES; i++) {
        const int16_t row = (int16_t)(top + 64 + i * 32);
        M_Label((VERDICT_TEXT)(VERDICT_STAGE_1 + i), left, row);
    }
    M_Label(VERDICT_FINAL_SCORE, left, top + 288);
    for (size_t i = 0; i < SESSION_STAGE_SCORES; i++) {
        const int16_t row = (int16_t)(top + 64 + i * 32);
        M_Score(left + 128, row, g_Session->stage_scores[i]);
    }
    M_Score(left + 128, top + 288, g_Session->score);
}
