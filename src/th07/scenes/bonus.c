#include "th07/scenes/bonus.h"

#include "th07/ascii.h"
#include "th07/engine_config.h"
#include "th07/replay.h"
#include "th07/session.h"
#include "th07/strings.h"

#include "core/base/color.h"
#include "core/math/x87.h"

#include <string.h>

// Places the calc and the draw just before th07/gui, where the original
// adds the bonus and draws its text.
#define M_CALC_PRIORITY 12
#define M_DRAW_PRIORITY 11

typedef struct {
    bool added;
    // Kept from the last stage into the next one, and shown on the calc
    // that pushes the bonus; in tens of points.
    int32_t total;
    // Taken as the bonus is pushed.
    int32_t point_items;
    int32_t cherry;
    int32_t graze;
} M_BONUS;

static M_BONUS m_Bonus;

static const STRING m_Ranks[] = {
    STRING_CLEAR_EASY,    STRING_CLEAR_NORMAL, STRING_CLEAR_HARD,
    STRING_CLEAR_LUNATIC, STRING_CLEAR_EXTRA,  STRING_CLEAR_PHANTASM,
};

static int32_t M_Wrap(const int64_t value)
{
    return (int32_t)(uint32_t)(uint64_t)value;
}

// After stage 6, and after stage 6 itself outside practice and outside a
// replay that does not hold stage 5.
static bool M_CountsLivesAndBombs(void)
{
    return g_Session->run.stage >= STAGE_EXTRA
        || (g_Session->run.stage == STAGE_6 && !g_Session->run.in_practice
            && (!g_Session->run.in_replay || Replay_HasStage(5)));
}

static void M_AddBonus(void)
{
    int32_t bonus = 0;
    bonus += g_Session->run.stage * 100000;
    bonus += m_Bonus.graze * 50;
    bonus += m_Bonus.point_items * 5000;
    bonus += m_Bonus.cherry;
    if (M_CountsLivesAndBombs()) {
        bonus += X87_Ftol(g_Session->player.lives) * 2000000;
        bonus += X87_Ftol(g_Session->player.bombs) * 400000;
    }
    switch (g_Session->run.difficulty) {
    case DIFFICULTY_EASY:
        bonus /= 2;
        break;
    case DIFFICULTY_HARD:
        bonus = M_Wrap((int64_t)bonus * 12) / 10;
        break;
    case DIFFICULTY_LUNATIC:
        bonus = M_Wrap((int64_t)bonus * 15) / 10;
        break;
    case DIFFICULTY_EXTRA:
    case DIFFICULTY_PHANTASM:
        bonus = M_Wrap((int64_t)bonus * 2);
        break;
    default:
        break;
    }
    // The penalty for starting with more lives applies on every
    // difficulty and in practice, though the stage clear text shows it
    // only below Extra and outside practice.
    switch (g_Session->run.start_lives) {
    case 3:
        bonus = M_Wrap((int64_t)bonus * 5) / 10;
        break;
    case 4:
        bonus = M_Wrap((int64_t)bonus * 2) / 10;
        break;
    default:
        break;
    }
    m_Bonus.total = bonus;
    // The original adds the bonus in ten calls, each dropping its last
    // digit.
    for (int32_t i = 0; i < 10; i++) {
        Session_AddScore(bonus);
    }
    m_Bonus.added = true;
}

static RESULT M_Begin(const SCENE from)
{
    m_Bonus.added = false;
    if (!g_Session->run.stage_cleared) {
        m_Bonus.total = 0;
    }
    m_Bonus.point_items = g_Session->player.point_items;
    m_Bonus.cherry = g_Session->cherry.max - g_Session->cherry.offset;
    m_Bonus.graze = g_Session->player.graze;
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    if (!m_Bonus.added) {
        M_AddBonus();
    }
    return CHAIN_CONTINUE;
}

static void M_Draw(void)
{
    VEC3 cursor = { 144.0f, 128.0f, 0.0f };
    if (g_EngineConfig->bonus_layout.center_title) {
        cursor.x = 200.0f - (float)strlen(g_Strings[STRING_CLEAR_STAGE]) * 8.0f;
    }
    Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0xff, 0x40));
    const STRING title = g_Session->run.stage < STAGE_6
        ? STRING_STAGE_CLEAR_TITLE
        : STRING_ALL_CLEAR_TITLE;
    Ascii_AddString(cursor, g_Strings[title]);
    cursor.y += 32.0f;
    Ascii_SetColor(COLOR_WHITE);
    Ascii_AddFormat(
        cursor, g_Strings[STRING_CLEAR_STAGE], g_Session->run.stage * 1000000);
    cursor.y += 16.0f;
    Ascii_SetColor(COLOR_ARGB(0xff, 0xe0, 0xe0, 0xff));
    Ascii_AddFormat(
        cursor, g_Strings[STRING_CLEAR_POINT], m_Bonus.point_items * 50000);
    cursor.y += 16.0f;
    Ascii_SetColor(COLOR_ARGB(0xff, 0xd0, 0xd0, 0xff));
    Ascii_AddFormat(cursor, g_Strings[STRING_CLEAR_GRAZE], m_Bonus.graze * 500);
    cursor.y += 16.0f;
    Ascii_AddFormat(
        cursor, g_Strings[STRING_CLEAR_CHERRY], m_Bonus.cherry * 10);
    if (M_CountsLivesAndBombs()) {
        cursor.y += 16.0f;
        Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0xff, 0x80));
        Ascii_AddFormat(
            cursor, g_Strings[STRING_CLEAR_PLAYER],
            X87_Ftol(g_Session->player.lives) * 20000000);
        cursor.y += 16.0f;
        Ascii_AddFormat(
            cursor, g_Strings[STRING_CLEAR_BOMB],
            X87_Ftol(g_Session->player.bombs) * 4000000);
    }
    cursor.y += 32.0f;
    if (g_Session->run.difficulty >= 0
        && g_Session->run.difficulty < DIFFICULTY_COUNT) {
        Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0x80, 0x80));
        Ascii_AddString(cursor, g_Strings[m_Ranks[g_Session->run.difficulty]]);
    }
    cursor.y += 16.0f;
    if (g_Session->run.difficulty < DIFFICULTY_EXTRA
        && !g_Session->run.in_practice
        && (g_Session->run.start_lives == 3
            || g_Session->run.start_lives == 4)) {
        Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0x80, 0x80));
        const STRING penalty = g_Session->run.start_lives == 3
            ? STRING_CLEAR_PENALTY_HALF
            : STRING_CLEAR_PENALTY_FIFTH;
        Ascii_AddString(cursor, g_Strings[penalty]);
        cursor.y += 16.0f;
    }
    Ascii_SetColor(COLOR_WHITE);
    Ascii_AddFormat(cursor, g_Strings[STRING_CLEAR_TOTAL], m_Bonus.total);
}

static void M_End(const SCENE to)
{
}

const SCENE_STRATEGY g_SceneBonus = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};
