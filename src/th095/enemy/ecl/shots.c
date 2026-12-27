#include "th095/enemy/ecl/vars.h"
#include "th095/enemy/ecl/vm.h"
#include "th095/enemy/pool.h"

#include "core/base/log.h"
#include "stg/random.h"

#include <string.h>

static bool m_FireLogged;
static bool m_StubLogged;

// Fires the pattern of instr, an opcode 86 to 94 one. Bullets are not
// ported: it logs once and does nothing.
static void M_Fire(const ENEMY *const enemy, const ECL_INSTR *const instr)
{
    if (!m_FireLogged) {
        LOG_WARNING(
            "ECL opcode %d fires bullets, which are not ported", instr->opcode);
        m_FireLogged = true;
    }
}

void EnemyEcl_UpdateShots(ENEMY *const enemy)
{
    if (enemy->life <= 0 || enemy->shot_interval <= 0) {
        return;
    }
    FrameTimer_Tick(&enemy->shot_timer, 1.0f);
    if (enemy->shot_timer.current >= enemy->shot_interval) {
        M_Fire(enemy, &enemy->held_shot);
        FrameTimer_Set(&enemy->shot_timer, 0);
    }
}

ECL_STEP EnemyEcl_Fire(ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    if (enemy->life <= 0) {
        return ECL_STEP_NEXT;
    }
    if (enemy->flags.hold_fire) {
        enemy->held_shot = *instr;
        return ECL_STEP_NEXT;
    }
    M_Fire(enemy, instr);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetInterval(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->shot_interval = EnemyEcl_GetIntArg(enemy, instr, 0);
    if (enemy->shot_interval == 0) {
        return ECL_STEP_NEXT;
    }
    if (instr->opcode == ECL_OP_SET_INTERVAL_RANDOM) {
        const uint32_t start =
            Random_U32InRange((uint32_t)enemy->shot_interval);
        FrameTimer_Set(&enemy->shot_timer, (int32_t)start);
    } else {
        FrameTimer_Reset(&enemy->shot_timer);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_HoldFire(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->flags.hold_fire = true;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ReleaseFire(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->flags.hold_fire = false;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetShotOffset(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->shot_offset.x = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->shot_offset.y = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->shot_offset.z = 0.0f;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ShotStub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    if (!m_StubLogged) {
        LOG_WARNING("ECL opcode %d is not ported", instr->opcode);
        m_StubLogged = true;
    }
    return ECL_STEP_NEXT;
}
