#include "tests/test.h"
#include "tests/th11/th11_enemy_setup.h"
#include "th11/anm.h"
#include "th11/enemy/ecl/host.h"
#include "th11/game_time.h"
#include "th11/random.h"

#include "core/math/common.h"

TEST(cartesian_motion_quantizes_negative_centipixels_in_order)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    ECL_ARG pos[] = { { .f = -0.001f }, { .f = -0.009f } };
    EnemySetup_Exec(actor, ECL_OP_MOVE_POS_ABS, pos, 2, 0);
    EnemySetup_CheckFloat(actor->final.pos.x, -0.01f);
    EnemySetup_CheckFloat(actor->final.pos.y, -0.01f);
    ECL_ARG velocity[] = { { .f = 0 }, { .f = 0.015f } };
    EnemySetup_Exec(actor, ECL_OP_MOVE_VEL_ABS, velocity, 2, 0);
    EnemySetup_Run(2);
    EnemySetup_CheckFloat(actor->abs.pos.x, 0.01f);
    EnemySetup_CheckFloat(actor->abs.pos.y, -0.01f);
    EnemySetup_End();
}

TEST(position_translation_boss_copy_bounds_and_merge_cover_both_motions)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    ENEMY *const boss = EnemySetup_Spawn();
    boss->final.pos = (VEC3) { 20, 80, 5 };
    EnemyPool_AssignBoss(0, boss);
    EnemySetup_Int(actor, ECL_OP_MOVE_TO_BOSS_ABS, 0);
    EnemySetup_Int(actor, ECL_OP_MOVE_TO_BOSS_REL, 0);
    EnemySetup_CheckFloat(actor->abs.pos.x, 20);
    EnemySetup_CheckFloat(actor->rel.pos.z, 5);
    ECL_ARG translation[] = { { .f = 2 }, { .f = 3 }, { .f = 4 } };
    EnemySetup_Exec(actor, ECL_OP_MOVE_ADD_ABS, translation, 3, 0);
    EnemySetup_Exec(actor, ECL_OP_MOVE_ADD_REL, translation, 3, 0);
    EnemySetup_CheckFloat(actor->abs.pos.z, 9);
    ECL_ARG bounds[] = { { .f = 0 }, { .f = 100 }, { .f = 10 }, { .f = 20 } };
    EnemySetup_Exec(actor, ECL_OP_SET_BOUNDS, bounds, 4, 0);
    Enemy_UpdatePosition(actor);
    EnemySetup_CheckFloat(actor->final.pos.x, 5);
    EnemySetup_CheckFloat(actor->final.pos.y, 110);
    EnemySetup_Int(actor, ECL_OP_CLEAR_BOUNDS, 0);
    for (int32_t i = 0; i < 6; i++) {
        actor->pairs[i].end_time = 3;
    }
    actor->abs_path.end_time = actor->rel_path.end_time = 3;
    EnemySetup_Int(actor, ECL_OP_RESET_MOTION, 0);
    EnemySetup_CheckFloat(actor->rel.pos.x, 0);
    CHECK_EQ_INT(actor->abs_path.end_time, 0);
    CHECK_EQ_INT(actor->rel_path.end_time, 0);
    for (int32_t i = 0; i < 6; i++) {
        CHECK_EQ_INT(actor->pairs[i].end_time, 0);
    }
    EnemySetup_End();
}

TEST(path_and_hermite_instructions_start_both_path_eases)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    const int16_t opcodes[] = {
        ECL_OP_MOVE_POS_TIME_ABS,
        ECL_OP_MOVE_POS_TIME_REL,
        ECL_OP_MOVE_POS_HERMITE_ABS,
        ECL_OP_MOVE_POS_HERMITE_REL,
    };
    for (int32_t i = 0; i < 4; i++) {
        ECL_ARG args[] = {
            { .i = 4 },
            { .i = 0 },
            { .f = 8 },
            { .f = 12 },
            {
                .f = 20,
            },
            {
                .f = 2,
            },
            {
                .f = 4,
            },
        };
        EnemySetup_Exec(actor, opcodes[i], args, 7, 0);
        ANM_INTERP_FLOAT *const tween =
            (i & 1) == 0 ? &actor->abs_path : &actor->rel_path;
        CHECK_EQ_INT(tween->end_time, 4);
        CHECK_EQ_INT(tween->mode, i < 2 ? 0 : 8);
        EnemySetup_CheckFloat(tween->goal[0], i < 2 ? 8 : 12);
        EnemySetup_CheckFloat(tween->goal[1], i < 2 ? 12 : 20);
        if (i >= 2) {
            EnemySetup_CheckFloat(tween->control[1], 8);
            EnemySetup_CheckFloat(tween->velocity[0], 2);
        }
    }
    EnemySetup_Int(actor, ECL_OP_RESET_MOTION, 0);
    ECL_ARG path[] = { { .i = 2 }, { .i = 0 }, { .f = 8 }, { .f = 100 } };
    EnemySetup_Exec(actor, ECL_OP_MOVE_POS_TIME_ABS, path, 4, 0);
    EnemySetup_Run(2);
    EnemySetup_CheckFloat(actor->abs.pos.x, 4);
    EnemySetup_Run(1);
    EnemySetup_CheckFloat(actor->abs.pos.x, 8);
    CHECK_EQ_INT(actor->abs_path.end_time, 0);
    EnemySetup_End();
}

TEST(heading_mirror_missing_operands_and_wrap_stage_angles_in_order)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    EnemySetup_Int(actor, ECL_OP_SET_MIRRORED, 1);
    ECL_ARG heading[] = { { .f = 0 }, { .f = 2 } };
    EnemySetup_Exec(actor, ECL_OP_MOVE_VEL_ABS, heading, 2, 0);
    EnemySetup_CheckFloat(actor->abs.angle, MATH_PI);
    EnemySetup_Exec(actor, ECL_OP_MOVE_VEL_REL, heading, 2, 0);
    EnemySetup_CheckFloat(actor->rel.speed, 2);
    ECL_ARG tween[] = { { .i = 4 }, { .i = 0 }, { .f = 0 }, { .f = -999999 } };
    EnemySetup_Exec(actor, ECL_OP_MOVE_VEL_TIME_ABS, tween, 4, 0);
    EnemySetup_Exec(actor, ECL_OP_MOVE_VEL_TIME_REL, tween, 4, 0);
    EnemySetup_CheckFloat(actor->pairs[0].goal.y, 2);
    EnemySetup_CheckFloat(actor->pairs[1].goal.x, MATH_PI);
    CHECK_EQ_INT(actor->pairs[0].end_time, 4);
    EnemySetup_End();
}

TEST(polar_and_ellipse_setups_keep_centers_and_leave_ellipse_pairs_inert)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    ECL_ARG orbit[] = {
        { .f = 0 },
        { .f = 0 },
        { .f = 10 },
        {
            .f = 1,
        },
        {
            .f = 0,
        },
        {
            .f = 2,
        },
    };
    EnemySetup_Exec(actor, ECL_OP_MOVE_ORBIT_ABS, orbit, 4, 0);
    EnemySetup_CheckFloat(actor->abs.velocity.y, 100);
    EnemySetup_CheckFloat(actor->abs.pos.x, 10);
    EnemySetup_Exec(actor, ECL_OP_MOVE_ORBIT_REL, orbit, 4, 0);
    EnemySetup_CheckFloat(actor->rel.pos.x, 10);
    EnemySetup_Exec(actor, ECL_OP_MOVE_ELLIPSE_ABS, orbit, 6, 0);
    EnemySetup_CheckFloat(actor->abs.pos.x, 20);
    EnemySetup_Exec(actor, ECL_OP_MOVE_ELLIPSE_REL, orbit, 6, 0);
    EnemySetup_CheckFloat(actor->rel.pos.x, 20);
    ECL_ARG ellipse[] = {
        { .i = 5 },
        { .i = 0 },
        { .f = 0 },
        { .f = 0 },
        {
            .f = 12,
        },
        {
            .f = 2,
        },
        {
            .f = 1,
        },
        {
            .f = 3,
        },
    };
    EnemySetup_Exec(actor, ECL_OP_MOVE_ELLIPSE_TIME_ABS, ellipse, 8, 0);
    EnemySetup_Exec(actor, ECL_OP_MOVE_ELLIPSE_TIME_REL, ellipse, 8, 0);
    CHECK_EQ_INT(actor->pairs[4].end_time, 5);
    CHECK_EQ_INT(actor->pairs[5].end_time, 5);
    EnemySetup_Run(2);
    CHECK_EQ_INT(actor->pairs[4].timer.current, 0);
    CHECK_EQ_INT(actor->pairs[5].timer.current, 0);
    ECL_ARG radial[] = {
        { .i = 5 }, { .i = 0 }, { .f = 0 }, { .f = 15 }, { .f = 3 },
    };
    EnemySetup_Exec(actor, ECL_OP_MOVE_ORBIT_TIME_ABS, radial, 5, 0);
    EnemySetup_Exec(actor, ECL_OP_MOVE_ORBIT_TIME_REL, radial, 5, 0);
    EnemySetup_CheckFloat(actor->pairs[0].goal.x, 0);
    EnemySetup_CheckFloat(actor->pairs[2].goal.x, 15);
    EnemySetup_CheckFloat(actor->pairs[3].goal.y, 3);
    EnemySetup_End();
}

TEST(center_instructions_fall_through_into_relative_ellipse)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    ECL_ARG args[] = {
        { .f = 5 },
        { .f = 6 },
        { .f = 7 },
        {
            .f = 8,
        },
        {
            .f = 9,
        },
        {
            .f = 10,
        },
    };
    EnemySetup_Exec(actor, ECL_OP_MOVE_ORIGIN_ABS, args, 6, 0);
    EnemySetup_CheckFloat(actor->abs.velocity.x, 5);
    const uint32_t ellipse = ENEMY_MOTION_ORBIT | ENEMY_MOTION_ELLIPSE;
    CHECK_EQ_INT(actor->rel.flags & ellipse, ellipse);
    EnemySetup_CheckFloat(actor->rel.radius, 7);
    EnemySetup_Exec(actor, ECL_OP_MOVE_ORIGIN_REL, args, 6, 0);
    EnemySetup_CheckFloat(actor->rel.velocity.x, 5);
    EnemySetup_End();
}

TEST(random_heading_instructions_consume_the_game_stream_once_per_motion)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    ECL_ARG args[] = { { .i = 4 }, { .i = 4 }, { .f = 2 } };
    const uint32_t generated = g_Random->generated;
    EnemySetup_Exec(actor, ECL_OP_MOVE_RANDOM_ABS, args, 3, 0);
    EnemySetup_Exec(actor, ECL_OP_MOVE_RANDOM_REL, args, 3, 0);
    CHECK_EQ_INT(g_Random->generated, generated + 4);
    EnemySetup_CheckFloat(actor->pairs[0].start.y, 2);
    EnemySetup_CheckFloat(actor->pairs[1].goal.y, 0);
    EnemySetup_End();
}

TEST(speed_boundaries_change_timer_rate_without_scaling_cartesian_displacement)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    ECL_ARG heading[] = { { .f = 0 }, { .f = 1 } };
    EnemySetup_Exec(actor, ECL_OP_MOVE_VEL_ABS, heading, 2, 0);
    GameTime_SlowDown(0.5f);
    EnemySetup_Run(2);
    EnemySetup_CheckFloat(actor->abs.pos.x, 1);
    EnemySetup_CheckFloat(actor->timer.elapsed, 1.5f);
    GameTime_SlowDown(1.0f);
    EnemySetup_Run(1);
    EnemySetup_CheckFloat(actor->abs.pos.x, 2);
    EnemySetup_CheckFloat(actor->timer.elapsed, 2.5f);
    EnemySetup_End();
}
