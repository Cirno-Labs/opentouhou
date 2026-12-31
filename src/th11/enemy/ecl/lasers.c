#include "th11/angle.h"
#include "th11/enemy/ecl/host.h"
#include "th11/laser_pool.h"

#include "core/base/log.h"

#include <string.h>

// The spawn speed of every beam, which no operand sets.
#define M_BEAM_SPEED 8.0f

static int32_t M_Integer(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t n)
{
    return EnemyEcl_GetIntArg(&enemy->script, instr, n);
}

static float M_Real(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t n)
{
    return EnemyEcl_GetFloatArg(&enemy->script, instr, n);
}

static bool M_IsVar(const ECL_INSTR *const instr, const int32_t n)
{
    return (instr->param_mask & (1u << n)) != 0;
}

// Fills in what a laser takes from shooter 0: its position and sounds,
// and its commands when commands is set.
static void M_FromShooter(
    const ENEMY *const enemy, LASER_SPAWN *const spawn, const bool commands)
{
    const BULLET_SHOOTER *const shooter = &enemy->shooters[0];
    spawn->pos = EnemyEcl_ShotPos(enemy, 0);
    spawn->sound = shooter->sound;
    spawn->command_sound = shooter->bullet_sound;
    if (commands) {
        memcpy(spawn->commands, shooter->commands, sizeof(spawn->commands));
    }
}

static void M_Line(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const ECL_OP op = instr->opcode;
    const bool additive = op == ECL_OP_LASER_LINE || op == ECL_OP_LASER_LINE_EX;
    const bool commands =
        op == ECL_OP_LASER_LINE_EX || op == ECL_OP_LASER_LINE_EX_OPAQUE;
    LASER_SPAWN spawn = { .kind = LASER_LINE };
    M_FromShooter(enemy, &spawn, commands);
    spawn.type = (int16_t)M_Integer(enemy, instr, 0);
    spawn.color = (int16_t)M_Integer(enemy, instr, 1);
    spawn.angle = M_Real(enemy, instr, 2);
    if (additive) {
        spawn.angle = Angle_Normalize(spawn.angle);
    }
    spawn.speed = M_Real(enemy, instr, 3);
    spawn.length = M_Real(enemy, instr, 4);
    spawn.max_length = M_Real(enemy, instr, 5);
    spawn.distance = M_Real(enemy, instr, 6);
    spawn.width = M_Real(enemy, instr, 7);
    spawn.flags = additive ? LASER_LINE_ADDITIVE : 0;
    LaserPool_Spawn(&spawn);
}

// Spawns a beam from shooter 0 and stores its id in operand 0 when that
// is a variable.
static void M_Beam(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const ECL_OP op = instr->opcode;
    const bool additive = op == ECL_OP_LASER_BEAM || op == ECL_OP_LASER_BEAM_EX;
    const bool commands =
        op == ECL_OP_LASER_BEAM_EX || op == ECL_OP_LASER_BEAM_EX_OPAQUE;
    LASER_SPAWN spawn = { .kind = LASER_BEAM, .speed = M_BEAM_SPEED };
    M_FromShooter(enemy, &spawn, commands);
    spawn.type = (int16_t)M_Integer(enemy, instr, 1);
    spawn.color = (int16_t)M_Integer(enemy, instr, 2);
    spawn.angle = M_Real(enemy, instr, 3);
    if (additive) {
        spawn.angle = Angle_Normalize(spawn.angle);
    }
    spawn.length = M_Real(enemy, instr, 4);
    spawn.max_length = M_Real(enemy, instr, 5);
    spawn.wait_frames = M_Integer(enemy, instr, 6);
    spawn.grow_frames = M_Integer(enemy, instr, 7);
    spawn.hold_frames = M_Integer(enemy, instr, 8);
    spawn.shrink_frames = M_Integer(enemy, instr, 9);
    spawn.width = M_Real(enemy, instr, 10);
    spawn.flags = (uint32_t)M_Integer(enemy, instr, 11) & ~LASER_BEAM_ADDITIVE;
    if (additive) {
        spawn.flags |= LASER_BEAM_ADDITIVE;
    }
    bool returns_id = M_IsVar(instr, 0);
    // Only the additive forms honour LASER_BEAM_SET_ID: the beam then
    // takes operand 0 as its id, and nothing is written back.
    if (additive && (spawn.flags & LASER_BEAM_SET_ID) != 0) {
        spawn.id = M_Integer(enemy, instr, 0);
        returns_id = false;
    }
    const int32_t id = LaserPool_Spawn(&spawn);
    if (returns_id) {
        void *const destination = EnemyEcl_GetIntVar(&enemy->script, instr, 0);
        memcpy(destination, &id, sizeof(id));
    }
}

// Changes one property of the laser whose id operand 0 holds; does
// nothing when no laser has that id.
static void M_Edit(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    LASER *const laser = LaserPool_Find(M_Integer(enemy, instr, 0));
    // The value operands are read only once the laser is found.
    if (laser == nullptr) {
        return;
    }
    switch (instr->opcode) {
    case ECL_OP_SET_LASER_POS: {
        // The original reads y before x.
        const float y = M_Real(enemy, instr, 2);
        const float x = M_Real(enemy, instr, 1);
        Laser_SetPosition(laser, (VEC3) { x, y, 0.0f });
        break;
    }
    case ECL_OP_SET_LASER_SOURCE: {
        const float y = M_Real(enemy, instr, 2);
        const float x = M_Real(enemy, instr, 1);
        Laser_SetSourceMotion(laser, (VEC3) { x, y, 0.0f });
        break;
    }
    case ECL_OP_SET_LASER_SPEED:
        Laser_SetSpeed(laser, M_Real(enemy, instr, 1));
        break;
    case ECL_OP_SET_LASER_WIDTH:
        Laser_SetWidth(laser, M_Real(enemy, instr, 1));
        break;
    case ECL_OP_SET_LASER_ANGLE:
        Laser_SetAngle(laser, M_Real(enemy, instr, 1));
        break;
    case ECL_OP_SET_LASER_TURN_SPEED:
        Laser_SetTurnSpeed(laser, M_Real(enemy, instr, 1));
        break;
    default:
        LOG_FATAL("0x%04x is not a laser edit", (uint16_t)instr->opcode);
    }
}

// Cancels every laser of the id in operand 0.
static void M_Cancel(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    LASER *laser = nullptr;
    while ((laser = LaserPool_Find(M_Integer(enemy, instr, 0))) != nullptr) {
        Laser_Cancel(laser, true, false);
        // Clearing the id lets the next search find the next laser.
        Laser_SetId(laser, 0);
    }
}

ECL_STEP EnemyEcl_ExecuteLaser(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    switch (instr->opcode) {
    case ECL_OP_LASER_LINE:
    case ECL_OP_LASER_LINE_OPAQUE:
    case ECL_OP_LASER_LINE_EX:
    case ECL_OP_LASER_LINE_EX_OPAQUE:
        M_Line(enemy, instr);
        break;
    case ECL_OP_LASER_BEAM:
    case ECL_OP_LASER_BEAM_OPAQUE:
    case ECL_OP_LASER_BEAM_EX:
    case ECL_OP_LASER_BEAM_EX_OPAQUE:
        M_Beam(enemy, instr);
        break;
    case ECL_OP_CANCEL_LASERS:
        M_Cancel(enemy, instr);
        break;
    case ECL_OP_SET_LASER_POS:
    case ECL_OP_SET_LASER_SOURCE:
    case ECL_OP_SET_LASER_SPEED:
    case ECL_OP_SET_LASER_WIDTH:
    case ECL_OP_SET_LASER_ANGLE:
    case ECL_OP_SET_LASER_TURN_SPEED:
        M_Edit(enemy, instr);
        break;
    default:
        LOG_FATAL("0x%04x is not a laser opcode", (uint16_t)instr->opcode);
    }
    return ECL_STEP_NEXT;
}
