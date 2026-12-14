#include "th09/enemy/ecl/vm.h"
#include "th09/enemy/pool.h"
#include "th09/session.h"
#include "th09/sound.h"

// ex_attack: sends extra attack kind from pos to the side other than
// side's. Functions 0 and 3 to 11 send theirs (ECL_FUNC), and nothing
// more.
static void M_SendExAttack(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const int32_t kind,
    [[maybe_unused]] const VEC3 pos)
{
}

static void M_SendExAttack1(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    M_SendExAttack(enemy->side, 1, enemy->move.pos);
}

static void M_SendExAttack7(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    M_SendExAttack(enemy->side, 7, enemy->move.pos);
}

static void M_SendExAttack8(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    M_SendExAttack(enemy->side, 8, enemy->move.pos);
}

static void M_SendExAttack9(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    M_SendExAttack(enemy->side, 9, enemy->move.pos);
}

static void M_SendExAttack10(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const VEC3 pos = {
        enemy->script.current->vars.floats2[0],
        enemy->script.current->vars.floats2[1],
        0.0f,
    };
    M_SendExAttack(enemy->side, 10, pos);
}

static void M_SendExAttack11(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const ECL_VARS *const vars = &enemy->script.current->vars;
    const VEC3 pos = { vars->floats2[0], vars->floats2[1], vars->floats[0] };
    M_SendExAttack(enemy->side, 11, pos);
}

static void M_SendExAttack12(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const ECL_VARS *const vars = &enemy->script.current->vars;
    const VEC3 pos = { vars->floats2[0], vars->floats2[1], vars->floats[0] };
    M_SendExAttack(enemy->side, 12, pos);
}

// Sends three, each toward a point 64 from pos at 72, 90 and 108
// degrees, which ex_attack takes with the send.
static void M_SendExAttack22(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    M_SendExAttack(enemy->side, 22, enemy->move.pos);
    M_SendExAttack(enemy->side, 22, enemy->move.pos);
    M_SendExAttack(enemy->side, 22, enemy->move.pos);
}

static void M_SendExAttack23(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    M_SendExAttack(enemy->side, 23, enemy->move.pos);
}

static void M_SendExAttack24(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    M_SendExAttack(enemy->side, 24, enemy->move.pos);
}

// Freezes both sides while word 1, never a variable, is set.
static void M_SetFrozen(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const bool frozen = instr->args[1].i != 0;
    Session_SetFrozen(enemy->side, frozen);
    Session_SetFrozen(enemy->side == SIDE_P1 ? SIDE_P2 : SIDE_P1, frozen);
    if (frozen) {
        Sound_PlayEffect(SOUND_EFFECT_TIME_STOP);
    }
}

// bullet_pool: stops every bullet of both sides at a random angle, to
// speed up again after 60 frames by floats[0].
static void M_ScatterBullets(
    [[maybe_unused]] ENEMY *const enemy,
    [[maybe_unused]] const ECL_INSTR *const instr)
{
}

const ECL_PATTERN g_EnemyEclPatterns[ECL_FUNC_COUNT] = {
    [ECL_FUNC_EX_ATTACK_1] = { .run = M_SendExAttack1 },
    [ECL_FUNC_SET_FROZEN] = { .run = M_SetFrozen },
    [ECL_FUNC_SCATTER_BULLETS] = { .run = M_ScatterBullets },
    [ECL_FUNC_EX_ATTACK_7] = { .run = M_SendExAttack7 },
    [ECL_FUNC_EX_ATTACK_9] = { .run = M_SendExAttack9 },
    [ECL_FUNC_EX_ATTACK_8] = { .run = M_SendExAttack8 },
    [ECL_FUNC_EX_ATTACK_10] = { .run = M_SendExAttack10 },
    [ECL_FUNC_EX_ATTACK_11] = { .run = M_SendExAttack11 },
    [ECL_FUNC_EX_ATTACK_12] = { .run = M_SendExAttack12 },
    [ECL_FUNC_EX_ATTACK_22] = { .run = M_SendExAttack22 },
    [ECL_FUNC_EX_ATTACK_23] = { .run = M_SendExAttack23 },
    [ECL_FUNC_EX_ATTACK_24] = { .run = M_SendExAttack24 },
};
