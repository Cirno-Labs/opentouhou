#include "th06/scenes/bonus.h"

#include "th06/ascii.h"
#include "th06/game_time.h"
#include "th06/session.h"

#include "core/base/color.h"
#include "core/base/utils.h"

#include <stddef.h>

// Places the calc and the draw just before th06/gui, where the original
// adds the bonus and draws its text.
#define M_CALC_PRIORITY 11
#define M_DRAW_PRIORITY 10

typedef struct {
    bool added;
    // Kept from the last stage into the next one, and shown on the calc
    // that pushes the bonus.
    int32_t total;
} M_BONUS;

static M_BONUS m_Bonus;

static const char *const m_Ranks[] = {
    "Easy Rank      * 0.5\n", "Normal Rank    * 1.0\n",
    "Hard Rank      * 1.2\n", "Lunatic Rank   * 1.5\n",
    "Extra Rank     * 2.0\n",
};

static int32_t M_Wrap(const int64_t value)
{
    return (int32_t)(uint32_t)(uint64_t)value;
}

static void M_AddBonus(void)
{
    int32_t bonus = 0;
    bonus += g_Session->run.stage * 1000;
    bonus += g_Session->player.graze * 10;
    bonus += g_Session->player.power * 100;
    bonus = M_Wrap((int64_t)bonus * g_Session->player.point_items);
    if (g_Session->run.stage >= STAGE_6) {
        bonus += g_Session->player.lives * 3000000;
        bonus += g_Session->player.bombs * 1000000;
    }
    switch (g_Session->run.difficulty) {
    case DIFFICULTY_EASY:
        bonus /= 2;
        bonus -= bonus % 10;
        break;
    case DIFFICULTY_HARD:
        bonus = M_Wrap((int64_t)bonus * 12) / 10;
        bonus -= bonus % 10;
        break;
    case DIFFICULTY_LUNATIC:
        bonus = M_Wrap((int64_t)bonus * 15) / 10;
        bonus -= bonus % 10;
        break;
    case DIFFICULTY_EXTRA:
        bonus = M_Wrap((int64_t)bonus * 2);
        bonus -= bonus % 10;
        break;
    default:
        break;
    }
    // The penalty for starting with more lives applies on every
    // difficulty and in practice, though the stage clear text shows it
    // only below the extra difficulty and outside practice.
    switch (g_Session->run.start_lives) {
    case 3:
        bonus = M_Wrap((int64_t)bonus * 5) / 10;
        bonus -= bonus % 10;
        break;
    case 4:
        bonus = M_Wrap((int64_t)bonus * 2) / 10;
        bonus -= bonus % 10;
        break;
    default:
        break;
    }
    m_Bonus.total = bonus;
    Session_AddScore((uint32_t)bonus);
    m_Bonus.added = true;
}

static RESULT M_Begin(const SCENE from)
{
    m_Bonus.added = false;
    if (!g_Session->run.stage_cleared) {
        m_Bonus.total = 0;
    }
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    if (!GameTime_IsFrozen() && !m_Bonus.added) {
        M_AddBonus();
    }
    return CHAIN_CONTINUE;
}

static void M_Draw(void)
{
    VEC3 cursor = { 74.0f, 128.0f, 0.0f };
    Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0xff, 0x40));
    Ascii_AddString(
        cursor,
        g_Session->run.stage < STAGE_6 ? "Stage Clear\n\n" : "All Clear!\n\n");
    cursor.y += 32.0f;
    Ascii_SetColor(COLOR_WHITE);
    Ascii_AddFormat(
        cursor, "Stage * 1000 = %5d\n", g_Session->run.stage * 1000);
    cursor.y += 16.0f;
    Ascii_SetColor(COLOR_ARGB(0xff, 0xe0, 0xe0, 0xff));
    Ascii_AddFormat(
        cursor, "Power *  100 = %5d\n", g_Session->player.power * 100);
    cursor.y += 16.0f;
    Ascii_SetColor(COLOR_ARGB(0xff, 0xd0, 0xd0, 0xff));
    Ascii_AddFormat(
        cursor, "Graze *   10 = %5d\n", g_Session->player.graze * 10);
    cursor.y += 16.0f;
    Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0x80, 0x80));
    Ascii_AddFormat(
        cursor, "    * Point Item %3d\n", g_Session->player.point_items);
    if (g_Session->run.stage >= STAGE_6) {
        cursor.y += 16.0f;
        Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0xff, 0x80));
        Ascii_AddFormat(
            cursor, "Player    = %8d\n", g_Session->player.lives * 3000000);
        cursor.y += 16.0f;
        Ascii_AddFormat(
            cursor, "Bomb      = %8d\n", g_Session->player.bombs * 1000000);
    }
    cursor.y += 32.0f;
    Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0x80, 0x80));
    if (g_Session->run.difficulty >= 0
        && (size_t)g_Session->run.difficulty < ARRAY_SIZE(m_Ranks)) {
        Ascii_AddString(cursor, m_Ranks[g_Session->run.difficulty]);
    }
    cursor.y += 16.0f;
    if (g_Session->run.difficulty < DIFFICULTY_EXTRA
        && !g_Session->run.in_practice) {
        if (g_Session->run.start_lives == 3
            || g_Session->run.start_lives == 4) {
            Ascii_AddString(
                cursor,
                g_Session->run.start_lives == 3 //
                    ? "Player Penalty * 0.5\n"
                    : "Player Penalty * 0.2\n");
            cursor.y += 16.0f;
        }
    }
    Ascii_SetColor(COLOR_WHITE);
    Ascii_AddFormat(cursor, "Total     = %8d", m_Bonus.total);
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
