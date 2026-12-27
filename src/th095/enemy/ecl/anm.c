#include "th095/enemy/ecl/vars.h"
#include "th095/enemy/ecl/vm.h"
#include "th095/enemy/pool.h"

// An enemy turns once its x velocity passes this.
#define M_TURN_DEAD_ZONE 0.01f

// Starts script on the sprite of enemy. The alternate scripts are of the
// same file: the scene loads no other.
static void M_Start(ENEMY *const enemy, const int32_t script)
{
    Anm_StartScript(&enemy->vm, ENEMY_POOL_ANM_SLOT, script);
}

static void M_SetTurns(
    ENEMY *const enemy, const int32_t idle, const int32_t left,
    const int32_t right, const int32_t from_left, const int32_t from_right,
    const int32_t extra)
{
    enemy->scripts.idle = (int16_t)idle;
    enemy->scripts.left = (int16_t)left;
    enemy->scripts.right = (int16_t)right;
    enemy->scripts.idle_from_left = (int16_t)from_left;
    enemy->scripts.idle_from_right = (int16_t)from_right;
    enemy->scripts.extra = (int16_t)extra;
    enemy->turn = ENEMY_TURN_UNSET;
}

static bool M_IsAlt(const ECL_INSTR *const instr)
{
    return instr->opcode >= ECL_OP_START_ALT_SCRIPT;
}

static ENEMY_TURN M_GetTurn(const ENEMY *const enemy)
{
    const float vx = enemy->velocity.x;
    const ENEMY_TURN negative =
        enemy->flags.mirrored ? ENEMY_TURN_RIGHT : ENEMY_TURN_LEFT;
    const ENEMY_TURN positive =
        enemy->flags.mirrored ? ENEMY_TURN_LEFT : ENEMY_TURN_RIGHT;
    if (vx < -M_TURN_DEAD_ZONE) {
        return negative;
    }
    if (vx > M_TURN_DEAD_ZONE) {
        return positive;
    }
    return ENEMY_TURN_IDLE;
}

void EnemyEcl_UpdateTurn(ENEMY *const enemy)
{
    if (enemy->life <= 0 || enemy->scripts.left < 0) {
        return;
    }
    const ENEMY_TURN turn = M_GetTurn(enemy);
    if (enemy->turn == turn) {
        return;
    }
    switch (turn) {
    case ENEMY_TURN_LEFT:
        M_Start(enemy, enemy->scripts.left);
        break;
    case ENEMY_TURN_RIGHT:
        M_Start(enemy, enemy->scripts.right);
        break;
    default:
        if (enemy->turn == ENEMY_TURN_UNSET) {
            M_Start(enemy, enemy->scripts.idle);
        } else if (enemy->turn == ENEMY_TURN_LEFT) {
            M_Start(enemy, enemy->scripts.idle_from_left);
        } else {
            M_Start(enemy, enemy->scripts.idle_from_right);
        }
        break;
    }
    enemy->turn = (uint8_t)turn;
}

ECL_STEP EnemyEcl_StartScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    M_Start(enemy, EnemyEcl_GetIntArg(enemy, instr, 0));
    enemy->flags.alt_anm = M_IsAlt(instr);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetTurnsFrom(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const int32_t first = EnemyEcl_GetIntArg(enemy, instr, 0);
    M_SetTurns(
        enemy, first, first + 1, first + 2, first + 3, first + 4, first + 5);
    enemy->flags.alt_anm = M_IsAlt(instr);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetTurns(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    int32_t words[6];
    for (int32_t i = 0; i < 6; i++) {
        words[i] = EnemyEcl_GetIntArg(enemy, instr, i);
    }
    M_SetTurns(
        enemy, words[0], words[1], words[2], words[3], words[4], words[5]);
    enemy->flags.alt_anm = M_IsAlt(instr);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_StartExtraScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    M_Start(enemy, enemy->scripts.extra);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_InterruptSprite(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->vm.pending_interrupt = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetSpriteRotation(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->vm.rotation.z = EnemyEcl_GetFloatArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetDrawList(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    if (instr->opcode == ECL_OP_SET_DRAW_LIST_2) {
        enemy->draw_list = 2;
    } else {
        enemy->draw_list = (uint8_t)EnemyEcl_GetIntArg(enemy, instr, 0);
    }
    return ECL_STEP_NEXT;
}
