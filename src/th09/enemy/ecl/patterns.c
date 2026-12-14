#include "th09/bullet_pool.h"
#include "th09/enemy/ecl/vm.h"
#include "th09/enemy/pool.h"
#include "th09/ex_attack.h"
#include "th09/session.h"
#include "th09/sound.h"

#include "core/math/common.h"
#include "core/math/x87.h"

// Starts extra attack kind at pos on the enemy's side, sent by the other
// side.
static void M_SendExAttack(
    const SIDE_ID side, const int32_t kind, const VEC3 pos)
{
    ExAttack_SendFromEnemy(kind, side, pos, (EX_ATTACK_AIM) {});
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

// Starts a stream of kind at the script's second floats, heading at its
// first float.
static void M_SendStream(const ENEMY *const enemy, const int32_t kind)
{
    const ECL_VARS *const vars = &enemy->script.current->vars;
    const VEC3 pos = { vars->floats2[0], vars->floats2[1], 0.0f };
    const EX_ATTACK_AIM aim = { .heading = vars->floats[0] };
    ExAttack_SendFromEnemy(kind, enemy->side, pos, aim);
}

static void M_SendExAttack11(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    M_SendStream(enemy, 11);
}

static void M_SendExAttack12(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    M_SendStream(enemy, 12);
}

// Starts three of type 22, each landing 64 from pos at 72, 90 and 108
// degrees and falling at that angle.
static void M_SendExAttack22(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    static const float angles[3] = {
        MATH_HALF_PI,
        MATH_PI_RATIO(2, 5),
        MATH_PI_RATIO(3, 5),
    };
    const VEC3 pos = enemy->move.pos;
    for (int32_t i = 0; i < 3; i++) {
        EX_ATTACK_AIM aim = { .heading = angles[i] };
        X87_SinCosScale(angles[i], 64.0f, &aim.landing.x, &aim.landing.y);
        aim.landing.x += pos.x;
        aim.landing.y += pos.y;
        ExAttack_SendFromEnemy(22, enemy->side, pos, aim);
    }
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

// Scatters the bullets of both sides, to speed up again by the script's
// first float.
static void M_ScatterBullets(
    ENEMY *const enemy, [[maybe_unused]] const ECL_INSTR *const instr)
{
    BulletPool_Scatter(enemy->side, enemy->script.current->vars.floats[0]);
    Sound_PlayEffect(SOUND_EFFECT_TIME_STOP);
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
