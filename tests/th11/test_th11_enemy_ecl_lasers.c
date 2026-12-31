#include "tests/test.h"
#include "tests/th11/th11_enemy_setup.h"
#include "th11/angle.h"
#include "th11/enemy/ecl/host.h"
#include "th11/enemy/pool.h"
#include "th11/laser_pool.h"

// Names the reference of the enemy's int_vars[0].
#define M_INT_VAR_0 (-9985)

static ENEMY *M_Begin(void)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    actor->final.pos = (VEC3) { 10.0f, 20.0f, 0.5f };
    EnemySetup_Int(actor, ECL_OP_RESET_SHOOTER, 0);
    ECL_ARG offset[] = { { .i = 0 }, { .f = 4.0f }, { .f = 5.0f } };
    EnemySetup_Exec(actor, ECL_OP_SET_SHOT_OFFSET, offset, 3, 0);
    ECL_ARG sound[] = { { .i = 0 }, { .i = 3 }, { .i = 9 } };
    EnemySetup_Exec(actor, ECL_OP_SET_SHOT_SOUND, sound, 3, 0);
    ECL_ARG command[] = {
        { .i = 0 },  { .i = 0 }, { .i = 0 },    { .i = 4 },
        { .i = 30 }, { .i = 1 }, { .f = 1.0f }, { .f = 2.0f },
    };
    EnemySetup_Exec(actor, ECL_OP_SET_SHOT_COMMAND, command, 8, 0);
    return actor;
}

static void M_Line(ENEMY *const actor, const int16_t opcode)
{
    ECL_ARG args[] = {
        { .i = 1 },     { .i = 2 },     { .f = 4.0f },  { .f = 3.0f },
        { .f = 10.0f }, { .f = 90.0f }, { .f = 50.0f }, { .f = 6.0f },
    };
    EnemySetup_Exec(actor, opcode, args, 8, 0);
}

static void M_Beam(
    ENEMY *const actor, const int16_t opcode, const int32_t first,
    const uint32_t flags, const uint16_t mask)
{
    ECL_ARG args[] = {
        { .i = first }, { .i = 1 },     { .i = 2 },
        { .f = 4.0f },  { .f = 10.0f }, { .f = 300.0f },
        { .i = 5 },     { .i = 6 },     { .i = 7 },
        { .i = 8 },     { .f = 12.0f }, { .i = (int32_t)flags },
    };
    EnemySetup_Exec(actor, opcode, args, 12, mask);
}

TEST(line_lasers_start_from_shooter_zero_with_its_sounds)
{
    ENEMY *const actor = M_Begin();
    M_Line(actor, ECL_OP_LASER_LINE);
    CHECK_EQ_INT(g_LaserPool->count, 1);
    const LASER *const laser = g_LaserPool->last;
    CHECK_EQ_INT(laser->kind, LASER_LINE);
    EnemySetup_CheckFloat(laser->spawn.pos.x, 14.0f);
    EnemySetup_CheckFloat(laser->spawn.pos.y, 25.0f);
    EnemySetup_CheckFloat(laser->spawn.pos.z, 0.5f);
    EnemySetup_CheckFloat(laser->spawn.angle, Angle_Normalize(4.0f));
    EnemySetup_CheckFloat(laser->spawn.speed, 3.0f);
    EnemySetup_CheckFloat(laser->spawn.length, 10.0f);
    EnemySetup_CheckFloat(laser->spawn.max_length, 90.0f);
    EnemySetup_CheckFloat(laser->spawn.distance, 50.0f);
    EnemySetup_CheckFloat(laser->spawn.width, 6.0f);
    CHECK_EQ_INT(laser->spawn.type, 1);
    CHECK_EQ_INT(laser->spawn.color, 2);
    CHECK_EQ_INT(laser->spawn.flags, LASER_LINE_ADDITIVE);
    CHECK_EQ_INT(laser->spawn.sound, 3);
    CHECK_EQ_INT(laser->spawn.command_sound, 9);
    CHECK_EQ_INT(laser->spawn.commands[0].flag, 0);
    EnemySetup_End();
}

TEST(opaque_and_ex_line_lasers_keep_the_angle_and_copy_commands)
{
    ENEMY *const actor = M_Begin();
    M_Line(actor, ECL_OP_LASER_LINE_EX_OPAQUE);
    const LASER *const laser = g_LaserPool->last;
    EnemySetup_CheckFloat(laser->spawn.angle, 4.0f);
    CHECK_EQ_INT(laser->spawn.flags, 0);
    CHECK_EQ_INT(laser->spawn.commands[0].flag, 4);
    CHECK_EQ_INT(laser->spawn.commands[0].frames, 30);
    M_Line(actor, ECL_OP_LASER_LINE_EX);
    CHECK_EQ_INT(g_LaserPool->last->spawn.flags, LASER_LINE_ADDITIVE);
    CHECK_EQ_INT(g_LaserPool->last->spawn.commands[0].count, 1);
    EnemySetup_End();
}

TEST(beams_return_their_id_or_take_a_set_one)
{
    ENEMY *const actor = M_Begin();
    M_Beam(actor, ECL_OP_LASER_BEAM, M_INT_VAR_0, 0, 1);
    const LASER *const beam = g_LaserPool->last;
    CHECK_EQ_INT(beam->kind, LASER_BEAM);
    CHECK_EQ_INT(actor->int_vars[0], beam->id);
    CHECK(beam->id != 0);
    EnemySetup_CheckFloat(beam->spawn.speed, 8.0f);
    EnemySetup_CheckFloat(beam->spawn.angle, Angle_Normalize(4.0f));
    EnemySetup_CheckFloat(beam->spawn.length, 10.0f);
    EnemySetup_CheckFloat(beam->spawn.max_length, 300.0f);
    CHECK_EQ_INT(beam->spawn.wait_frames, 5);
    CHECK_EQ_INT(beam->spawn.grow_frames, 6);
    CHECK_EQ_INT(beam->spawn.hold_frames, 7);
    CHECK_EQ_INT(beam->spawn.shrink_frames, 8);
    EnemySetup_CheckFloat(beam->spawn.width, 12.0f);
    CHECK_EQ_INT(beam->spawn.flags, LASER_BEAM_ADDITIVE);
    CHECK_EQ_INT(beam->spawn.sound, 3);
    actor->int_vars[0] = 0;
    M_Beam(actor, ECL_OP_LASER_BEAM, 77, LASER_BEAM_SET_ID, 0);
    CHECK_EQ_INT(g_LaserPool->last->id, 77);
    CHECK_EQ_INT(actor->int_vars[0], 0);
    EnemySetup_End();
}

TEST(opaque_beams_clear_the_additive_bit_and_ignore_a_set_id)
{
    ENEMY *const actor = M_Begin();
    const uint32_t flags = LASER_BEAM_ADDITIVE | LASER_BEAM_SET_ID;
    M_Beam(actor, ECL_OP_LASER_BEAM_EX_OPAQUE, M_INT_VAR_0, flags, 1);
    const LASER *const beam = g_LaserPool->last;
    CHECK_EQ_INT(beam->spawn.flags, LASER_BEAM_SET_ID);
    EnemySetup_CheckFloat(beam->spawn.angle, 4.0f);
    CHECK_EQ_INT(beam->spawn.commands[0].flag, 4);
    CHECK_EQ_INT(beam->id, 0);
    CHECK(actor->int_vars[0] != 0);
    EnemySetup_End();
}

TEST(edits_change_the_laser_of_an_id)
{
    ENEMY *const actor = M_Begin();
    M_Beam(actor, ECL_OP_LASER_BEAM, M_INT_VAR_0, 0, 1);
    const int32_t id = actor->int_vars[0];
    const LASER *const beam = g_LaserPool->last;
    ECL_ARG pos[] = { { .i = id }, { .f = 30.0f }, { .f = 40.0f } };
    EnemySetup_Exec(actor, ECL_OP_SET_LASER_POS, pos, 3, 0);
    EnemySetup_CheckFloat(beam->pos.x, 30.0f);
    EnemySetup_CheckFloat(beam->pos.y, 40.0f);
    EnemySetup_CheckFloat(beam->pos.z, 0.0f);
    ECL_ARG source[] = { { .i = id }, { .f = 1.0f }, { .f = -1.0f } };
    EnemySetup_Exec(actor, ECL_OP_SET_LASER_SOURCE, source, 3, 0);
    EnemySetup_CheckFloat(beam->spawn.velocity.x, 1.0f);
    EnemySetup_CheckFloat(beam->spawn.velocity.y, -1.0f);
    ECL_ARG value[] = { { .i = id }, { .f = 2.5f } };
    EnemySetup_Exec(actor, ECL_OP_SET_LASER_SPEED, value, 2, 0);
    EnemySetup_CheckFloat(beam->speed, 2.5f);
    EnemySetup_Exec(actor, ECL_OP_SET_LASER_WIDTH, value, 2, 0);
    EnemySetup_CheckFloat(beam->width, 2.5f);
    EnemySetup_Exec(actor, ECL_OP_SET_LASER_ANGLE, value, 2, 0);
    EnemySetup_CheckFloat(beam->angle, 2.5f);
    EnemySetup_Exec(actor, ECL_OP_SET_LASER_TURN_SPEED, value, 2, 0);
    EnemySetup_CheckFloat(beam->spawn.turn_speed, 2.5f);
    ECL_ARG missing[] = { { .i = id + 1 }, { .f = 9.0f } };
    EnemySetup_Exec(actor, ECL_OP_SET_LASER_SPEED, missing, 2, 0);
    EnemySetup_CheckFloat(beam->speed, 2.5f);
    EnemySetup_End();
}

TEST(cancel_removes_every_laser_of_an_id)
{
    ENEMY *const actor = M_Begin();
    M_Beam(actor, ECL_OP_LASER_BEAM, 5, LASER_BEAM_SET_ID, 0);
    const LASER *const first = g_LaserPool->last;
    M_Beam(actor, ECL_OP_LASER_BEAM, 5, LASER_BEAM_SET_ID, 0);
    const LASER *const second = g_LaserPool->last;
    M_Beam(actor, ECL_OP_LASER_BEAM, 6, LASER_BEAM_SET_ID, 0);
    const LASER *const other = g_LaserPool->last;
    EnemySetup_Int(actor, ECL_OP_CANCEL_LASERS, 5);
    CHECK_EQ_INT(first->state, LASER_REMOVED);
    CHECK_EQ_INT(second->state, LASER_REMOVED);
    CHECK_EQ_INT(first->id, 0);
    CHECK_EQ_INT(second->id, 0);
    CHECK(other->state != LASER_REMOVED);
    CHECK_EQ_INT(other->id, 6);
    EnemySetup_End();
}
