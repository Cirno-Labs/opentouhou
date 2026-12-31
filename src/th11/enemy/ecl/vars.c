#include "th11/enemy/ecl/vars.h"

#include "th11/player/character.h"
#include "th11/random.h"
#include "th11/session.h"

#include "core/base/assert.h"
#include "core/math/common.h"
#include "core/math/x87.h"

static ENEMY *M_Boss(const ENEMY *const enemy)
{
    ENEMY *const boss = enemy->pool->bosses[0];
    ASSERT(boss != nullptr);
    return boss;
}

static float M_Angle(const VEC3 from, const VEC3 to)
{
    const float x = to.x - from.x;
    const float y = to.y - from.y;
    return x == 0.0f && y == 0.0f ? MATH_HALF_PI : X87_Atan2(y, x);
}

static float M_RandomAngle(void)
{
    return (float)(Random_F32Signed() * (double)MATH_PI);
}

int32_t *EnemyEcl_GlobalIntPointer(ENEMY *const enemy, const int32_t reference)
{
    if (reference >= ECL_VAR_I0 && reference <= ECL_VAR_I3) {
        return &enemy->int_vars[reference - ECL_VAR_I0];
    }
    if (reference >= ECL_VAR_G0 && reference <= ECL_VAR_G2) {
        return &enemy->pool->int_vars[reference - ECL_VAR_G0];
    }
    if (reference >= ECL_VAR_BOSS_I0 && reference <= ECL_VAR_BOSS_I3) {
        return &M_Boss(enemy)->int_vars[reference - ECL_VAR_BOSS_I0];
    }
    return nullptr;
}

float *EnemyEcl_GlobalFloatPointer(ENEMY *const enemy, const int32_t reference)
{
    if (reference >= ECL_VAR_F0 && reference <= ECL_VAR_F3) {
        return &enemy->float_vars[reference - ECL_VAR_F0];
    }
    if (reference >= ECL_VAR_F4 && reference <= ECL_VAR_F7) {
        return &enemy->float_vars[reference - ECL_VAR_F4 + 4];
    }
    if (reference >= ECL_VAR_BOSS_F0 && reference <= ECL_VAR_BOSS_F3) {
        return &M_Boss(enemy)->float_vars[reference - ECL_VAR_BOSS_F0];
    }
    return nullptr;
}

float EnemyEcl_ReadGlobalFloat(ENEMY *const enemy, const int32_t reference)
{
    const int32_t *const integer = EnemyEcl_GlobalIntPointer(enemy, reference);
    if (integer != nullptr) {
        return (float)*integer;
    }
    const float *const real = EnemyEcl_GlobalFloatPointer(enemy, reference);
    if (real != nullptr) {
        return *real;
    }
    switch (reference) {
    case ECL_VAR_RANDOM_U32:
        return (float)Random_U32();
    case ECL_VAR_RANDOM_UNIT:
        return Random_F32();
    case ECL_VAR_RANDOM_SIGNED:
        return Random_F32Signed();
    case ECL_VAR_RANDOM_ANGLE:
        return M_RandomAngle();
    case ECL_VAR_X:
    case ECL_VAR_X_2:
        return enemy->final.pos.x;
    case ECL_VAR_Y:
    case ECL_VAR_Y_2:
        return enemy->final.pos.y;
    case ECL_VAR_ABS_X:
    case ECL_VAR_ABS_X_2:
        return enemy->abs.pos.x;
    case ECL_VAR_ABS_Y:
    case ECL_VAR_ABS_Y_2:
        return enemy->abs.pos.y;
    case ECL_VAR_REL_X:
    case ECL_VAR_REL_X_2:
        return enemy->rel.pos.x;
    case ECL_VAR_REL_Y:
    case ECL_VAR_REL_Y_2:
        return enemy->rel.pos.y;
    case ECL_VAR_PLAYER_X:
    case ECL_VAR_PLAYER_X_2:
        return g_Player->movement.pos.x;
    case ECL_VAR_PLAYER_Y:
    case ECL_VAR_PLAYER_Y_2:
        return g_Player->movement.pos.y;
    case ECL_VAR_PLAYER_ANGLE:
        return M_Angle(enemy->final.pos, g_Player->movement.pos);
    case ECL_VAR_TIME:
        return enemy->timer.elapsed;
    case ECL_VAR_TIMED_OUT:
        return (float)((enemy->flags & ENEMY_FLAG_TIMED_OUT) != 0);
    case ECL_VAR_ABS_ANGLE:
        return enemy->abs.angle;
    case ECL_VAR_REL_ANGLE:
        return enemy->rel.angle;
    case ECL_VAR_MOVE_ANGLE:
        return X87_Atan2(enemy->final.velocity.y, enemy->final.velocity.x);
    case ECL_VAR_ABS_SPEED:
        return enemy->abs.speed;
    case ECL_VAR_REL_SPEED:
        return enemy->rel.speed;
    case ECL_VAR_ABS_RADIUS:
        return enemy->abs.radius;
    case ECL_VAR_REL_RADIUS:
        return enemy->rel.radius;
    case ECL_VAR_BOSS_X:
        return M_Boss(enemy)->final.pos.x;
    case ECL_VAR_BOSS_Y:
        return M_Boss(enemy)->final.pos.y;
    case ECL_VAR_RANK:
        return (float)g_Session->rank;
    case ECL_VAR_DIFFICULTY:
        return (float)g_Session->run.difficulty;
    case ECL_VAR_ONE:
        return 1.0f;
    case ECL_VAR_PLAYER_ANGLE_ABS:
        return M_Angle(enemy->abs.pos, g_Player->movement.pos);
    case ECL_VAR_PLAYER_ANGLE_REL:
        return M_Angle(enemy->rel.pos, g_Player->movement.pos);
    case ECL_VAR_LIFE:
        return (float)enemy->life;
    case ECL_VAR_EASY:
    case ECL_VAR_NORMAL:
    case ECL_VAR_HARD:
    case ECL_VAR_LUNATIC:
        return (float)(g_Session->run.difficulty == reference - ECL_VAR_EASY);
    case ECL_VAR_ENEMY_COUNT:
        return (float)enemy->pool->count;
    case ECL_VAR_SHOT_TYPE:
        return (float)(g_Session->run.character * PARTNER_COUNT
                       + g_Session->run.partner);
    case ECL_VAR_PLAYER_DISTANCE: {
        const VEC3 player = g_Player->movement.pos;
        const float dx = enemy->final.pos.x - player.x;
        const float dy = enemy->final.pos.y - player.y;
        return X87_Sqrt(dx * dx + dy * dy);
    }
    default:
        return 0.0f;
    }
}

int32_t EnemyEcl_ReadGlobalInt(ENEMY *const enemy, const int32_t reference)
{
    const int32_t *const integer = EnemyEcl_GlobalIntPointer(enemy, reference);
    if (integer != nullptr) {
        return *integer;
    }
    switch (reference) {
    case ECL_VAR_RANDOM_U32:
        return (int32_t)Random_U32();
    case ECL_VAR_TIME:
        return enemy->timer.current;
    case ECL_VAR_SPRITE_VALUE: {
        ANM_VM *const vm = Anm_Find(enemy->sprites[0]);
        ASSERT(vm != nullptr);
        return vm->script_index;
    }
    case ECL_VAR_RANK:
        return g_Session->rank;
    case ECL_VAR_DIFFICULTY:
        return g_Session->run.difficulty;
    case ECL_VAR_LIFE:
        return enemy->life;
    case ECL_VAR_ENEMY_COUNT:
        return enemy->pool->count;
    case ECL_VAR_RANDOM_ANGLE:
    case ECL_VAR_PLAYER_ANGLE:
    case ECL_VAR_PLAYER_ANGLE_ABS:
    case ECL_VAR_PLAYER_ANGLE_REL:
        return 0;
    default:
        return X87_Ftol(EnemyEcl_ReadGlobalFloat(enemy, reference));
    }
}
