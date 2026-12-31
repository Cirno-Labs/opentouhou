#include "th11/bullet_pool.h"
#include "th11/enemy/ecl/host.h"
#include "th11/gui.h"
#include "th11/laser_pool.h"
#include "th11/screen_effect.h"
#include "th11/stage.h"

#include "core/base/log.h"
#include "core/base/result.h"

static int32_t M_Integer(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t n)
{
    return EnemyEcl_GetIntArg(&enemy->script, instr, n);
}

ECL_STEP EnemyEcl_ExecuteWorld(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    switch (instr->opcode) {
    case ECL_OP_SHAKE_SCREEN: {
        const int32_t duration = M_Integer(enemy, instr, 0);
        const int32_t from = M_Integer(enemy, instr, 1);
        const int32_t to = M_Integer(enemy, instr, 2);
        ScreenEffect_Shake(duration, from, to);
        break;
    }
    case ECL_OP_START_MSG:
        // The clears run even when the dialogue fails to start.
        Result_Log(Gui_StartMsg(M_Integer(enemy, instr, 0)), LOG_LEVEL_ERROR);
        BulletPool_ClearRect();
        LaserPool_CancelAll();
        EnemyPool_KillAll();
        break;
    case ECL_OP_WAIT_MSG:
        if (Gui_IsMsgRunning() && Gui_GetMsgDelay() == 0) {
            return ECL_STEP_WAIT;
        }
        break;
    case ECL_OP_SET_PROGRESS:
        Gui_SetProgress(M_Integer(enemy, instr, 0));
        break;
    case ECL_OP_FREE_LASERS:
        LaserPool_FreeAll();
        break;
    case ECL_OP_BULLETS_TO_ITEMS:
        BulletPool_ClearRectToItems();
        LaserPool_CancelAllToItems();
        break;
    case ECL_OP_SEEK_STAGE_SCRIPT:
        Stage_SeekScript(M_Integer(enemy, instr, 0));
        break;
    default:
        LOG_FATAL("0x%04x is not a world opcode", (uint16_t)instr->opcode);
    }
    return ECL_STEP_NEXT;
}
