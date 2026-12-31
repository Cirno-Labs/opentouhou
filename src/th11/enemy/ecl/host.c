#include "th11/enemy/ecl/host.h"

#include "th11/enemy/ecl/vars.h"

#include "core/base/log.h"

static ECL_STEP M_Execute(
    void *const context, ECL_SCRIPT *const script, const ECL_INSTR *const instr)
{
    ENEMY *const enemy = context;
    switch (instr->opcode) {
    case ECL_OP_SPAWN:
    case ECL_OP_SPAWN_ABS:
    case ECL_OP_SPAWN_MIRRORED:
    case ECL_OP_SPAWN_ABS_MIRRORED:
    case ECL_OP_SPAWN_NO_BOSS:
    case ECL_OP_SPAWN_ABS_NO_BOSS:
    case ECL_OP_SPAWN_MIRRORED_NO_BOSS:
    case ECL_OP_SPAWN_ABS_MIRRORED_NO_BOSS:
    case ECL_OP_SPAWN_3D:
    case ECL_OP_SPAWN_3D_NO_BOSS:
        return EnemyEcl_ExecuteSpawn(enemy, instr);
    case ECL_OP_SELECT_ANM:
    case ECL_OP_SET_SPRITE:
    case ECL_OP_SET_MAIN_SPRITE:
    case ECL_OP_EFFECT_AT:
    case ECL_OP_EFFECT:
    case ECL_OP_SET_SPRITE_ALT:
    case ECL_OP_EFFECT_BACK_AT:
    case ECL_OP_EFFECT_ROTATED:
    case ECL_OP_SET_SPRITE_ALT_OFFSET:
    case ECL_OP_INTERRUPT_SPRITE:
    case ECL_OP_RESET_MAIN_SPRITE:
    case ECL_OP_SET_SPRITE_ANGLE:
        return EnemyEcl_ExecuteAnm(enemy, instr);
    case ECL_OP_MOVE_POS_ABS:
    case ECL_OP_MOVE_POS_TIME_ABS:
    case ECL_OP_MOVE_POS_REL:
    case ECL_OP_MOVE_POS_TIME_REL:
    case ECL_OP_MOVE_VEL_ABS:
    case ECL_OP_MOVE_VEL_TIME_ABS:
    case ECL_OP_MOVE_VEL_REL:
    case ECL_OP_MOVE_VEL_TIME_REL:
    case ECL_OP_MOVE_ORBIT_ABS:
    case ECL_OP_MOVE_ORBIT_TIME_ABS:
    case ECL_OP_MOVE_ORBIT_REL:
    case ECL_OP_MOVE_ORBIT_TIME_REL:
    case ECL_OP_MOVE_RANDOM_ABS:
    case ECL_OP_MOVE_RANDOM_REL:
    case ECL_OP_MOVE_TO_BOSS_ABS:
    case ECL_OP_MOVE_TO_BOSS_REL:
    case ECL_OP_MOVE_ADD_ABS:
    case ECL_OP_MOVE_ADD_REL:
    case ECL_OP_MOVE_ORIGIN_ABS:
    case ECL_OP_MOVE_ORIGIN_REL:
    case ECL_OP_MOVE_ELLIPSE_ABS:
    case ECL_OP_MOVE_ELLIPSE_TIME_ABS:
    case ECL_OP_MOVE_ELLIPSE_REL:
    case ECL_OP_MOVE_ELLIPSE_TIME_REL:
    case ECL_OP_MOVE_POS_HERMITE_ABS:
    case ECL_OP_MOVE_POS_HERMITE_REL:
    case ECL_OP_RESET_MOTION:
    case ECL_OP_SET_BOUNDS:
    case ECL_OP_CLEAR_BOUNDS:
        return EnemyEcl_ExecuteMove(enemy, instr);
    case ECL_OP_SET_MIRRORED:
    case ECL_OP_SET_HITBOX:
    case ECL_OP_SET_CONTACT_BOX:
    case ECL_OP_SET_FLAGS:
    case ECL_OP_CLEAR_FLAGS:
    case ECL_OP_CLEAR_EXTRA_DROPS:
    case ECL_OP_SET_EXTRA_DROP_COUNT:
    case ECL_OP_SET_DROP_SPREAD:
    case ECL_OP_DROP_ITEMS:
    case ECL_OP_SET_MAIN_DROP:
    case ECL_OP_SET_LIFE:
    case ECL_OP_SET_BOSS:
    case ECL_OP_RESET_TIMER:
    case ECL_OP_SET_INTERRUPT:
    case ECL_OP_SET_INVULNERABLE_TIMER:
    case ECL_OP_PLAY_SOUND:
    case ECL_OP_WAIT_BOSS_CLEAR:
    case ECL_OP_SET_TIME_CALLBACK:
    case ECL_OP_SPELL_START:
    case ECL_OP_SPELL_END:
    case ECL_OP_KILL_ALL_ENEMIES:
    case ECL_OP_SET_SHOOT_RANGE:
    case ECL_OP_SET_BOSS_SECTION:
    case ECL_OP_SPELL_START_ALT:
    case ECL_OP_SELECT_BY_RANK_FLOAT_3:
    case ECL_OP_SELECT_BY_RANK_FLOAT_5:
    case ECL_OP_LERP_BY_RANK_FLOAT:
    case ECL_OP_SELECT_BY_RANK_INT_3:
    case ECL_OP_SELECT_BY_RANK_INT_5:
    case ECL_OP_LERP_BY_RANK_INT:
    case ECL_OP_SELECT_BY_DIFFICULTY_INT:
    case ECL_OP_SELECT_BY_DIFFICULTY_FLOAT:
    case ECL_OP_SPELL_START_DIFFICULTY:
    case ECL_OP_SPELL_START_DIFFICULTY_1:
    case ECL_OP_SPELL_START_DIFFICULTY_2:
    case ECL_OP_SET_BOSS_LIVES:
    case ECL_OP_SET_CONTACT_TIMER:
    case ECL_OP_FREEZE_SPELL_BONUS:
    case ECL_OP_STOP_SPELL_RING:
    case ECL_OP_SET_UNTARGETED:
    case ECL_OP_SET_COVERED_SCRIPT:
    case ECL_OP_SET_GAME_SPEED:
    case ECL_OP_WAIT_BY_DIFFICULTY:
    case ECL_OP_SET_PURPLE_FLASH:
    case ECL_OP_SET_GROUP:
    case ECL_OP_KILL_ENEMY_GROUP:
    case ECL_OP_SET_ANM_LAYER_BASE:
    case ECL_OP_ANGLE_TO_PLAYER_FROM:
    case ECL_OP_SET_RIPPLE:
    case ECL_OP_SET_PLAYER_ENABLED:
    case ECL_OP_ADD_SCORE_POPUP:
        return EnemyEcl_ExecuteSelf(enemy, instr);
    case ECL_OP_RESET_SHOOTER:
    case ECL_OP_FIRE:
    case ECL_OP_SET_SHOT_TYPE:
    case ECL_OP_SET_SHOT_OFFSET:
    case ECL_OP_SET_SHOT_OFFSET_POLAR:
    case ECL_OP_SET_SHOT_SPAWN_DISTANCE:
    case ECL_OP_SET_SHOT_ORIGIN:
    case ECL_OP_SET_SHOT_ANGLE:
    case ECL_OP_SET_SHOT_SPEED:
    case ECL_OP_SET_SHOT_COUNT:
    case ECL_OP_SET_SHOT_SPEED_BY_DIFFICULTY:
    case ECL_OP_SET_SHOT_COUNT_BY_DIFFICULTY:
    case ECL_OP_SET_SHOT_SPEED_BY_RANK_3:
    case ECL_OP_SET_SHOT_SPEED_BY_RANK_5:
    case ECL_OP_LERP_SHOT_SPEED_BY_RANK:
    case ECL_OP_SET_SHOT_COUNT_BY_RANK_3:
    case ECL_OP_SET_SHOT_COUNT_BY_RANK_5:
    case ECL_OP_LERP_SHOT_COUNT_BY_RANK:
    case ECL_OP_SET_SHOT_AIM:
    case ECL_OP_SET_SHOT_SOUND:
    case ECL_OP_SET_SHOT_COMMAND:
    case ECL_OP_COPY_SHOOTER:
    case ECL_OP_CLEAR_RADIUS_TO_ITEMS:
    case ECL_OP_CLEAR_RADIUS:
    case ECL_OP_CLEAR_RADIUS_TO_ITEMS_BUT_COUNTDOWN:
    case ECL_OP_CLEAR_RADIUS_BUT_COUNTDOWN:
        return EnemyEcl_ExecuteShot(enemy, instr);
    case ECL_OP_LASER_LINE:
    case ECL_OP_LASER_BEAM:
    case ECL_OP_SET_LASER_POS:
    case ECL_OP_SET_LASER_SOURCE:
    case ECL_OP_SET_LASER_SPEED:
    case ECL_OP_SET_LASER_WIDTH:
    case ECL_OP_SET_LASER_ANGLE:
    case ECL_OP_SET_LASER_TURN_SPEED:
    case ECL_OP_LASER_LINE_OPAQUE:
    case ECL_OP_LASER_BEAM_OPAQUE:
    case ECL_OP_LASER_LINE_EX:
    case ECL_OP_LASER_BEAM_EX:
    case ECL_OP_LASER_LINE_EX_OPAQUE:
    case ECL_OP_LASER_BEAM_EX_OPAQUE:
    case ECL_OP_CANCEL_LASERS:
        return EnemyEcl_ExecuteLaser(enemy, instr);
    case ECL_OP_SHAKE_SCREEN:
    case ECL_OP_START_MSG:
    case ECL_OP_WAIT_MSG:
    case ECL_OP_SET_PROGRESS:
    case ECL_OP_FREE_LASERS:
    case ECL_OP_BULLETS_TO_ITEMS:
    case ECL_OP_SEEK_STAGE_SCRIPT:
        return EnemyEcl_ExecuteWorld(enemy, instr);
    case 0x1bb:
    case 0x1bc:
    case 0x1bd:
    case 0x1c1:
        LOG_FATAL(
            "TH11 enemy ECL opcode 0x%04x is not implemented yet",
            (uint16_t)instr->opcode);
    default:
        return ECL_STEP_NEXT;
    }
}

static int32_t M_ReadInt(void *const context, const int32_t reference)
{
    return EnemyEcl_ReadGlobalInt(context, reference);
}

static int32_t *M_IntPointer(void *const context, const int32_t reference)
{
    return EnemyEcl_GlobalIntPointer(context, reference);
}

static float M_ReadFloat(void *const context, const int32_t reference)
{
    return EnemyEcl_ReadGlobalFloat(context, reference);
}

static float *M_FloatPointer(void *const context, const int32_t reference)
{
    return EnemyEcl_GlobalFloatPointer(context, reference);
}

const ECL_HOST g_EclEnemyHost = {
    .execute = M_Execute,
    .read_int = M_ReadInt,
    .int_pointer = M_IntPointer,
    .read_float = M_ReadFloat,
    .float_pointer = M_FloatPointer,
};
