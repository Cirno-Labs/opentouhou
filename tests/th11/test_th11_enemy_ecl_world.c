#include "tests/test.h"
#include "tests/th11/th11_enemy_setup.h"
#include "th11/enemy/ecl/host.h"
#include "th11/enemy/pool.h"
#include "th11/laser_pool.h"

static void M_Line(ENEMY *const actor)
{
    EnemySetup_Int(actor, ECL_OP_RESET_SHOOTER, 0);
    ECL_ARG args[] = {
        { .i = 1 },     { .i = 2 },     { .f = 4.0f },  { .f = 3.0f },
        { .f = 10.0f }, { .f = 90.0f }, { .f = 50.0f }, { .f = 6.0f },
    };
    EnemySetup_Exec(actor, ECL_OP_LASER_LINE, args, 8, 0);
}

TEST(free_lasers_frees_every_live_laser)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    M_Line(actor);
    CHECK_EQ_INT(g_LaserPool->count, 1);
    EnemySetup_Exec(actor, ECL_OP_FREE_LASERS, nullptr, 0, 0);
    CHECK(g_LaserPool->last->cancelled != 0);
    EnemySetup_End();
}

TEST(start_msg_kills_enemies_and_cancels_lasers_without_a_script)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    ENEMY *const other = EnemySetup_Spawn();
    M_Line(actor);
    const LASER *const laser = g_LaserPool->last;
    CHECK(laser->state != LASER_REMOVED);
    EnemySetup_Int(actor, ECL_OP_START_MSG, 0);
    CHECK((other->flags & ENEMY_FLAG_REMOVED) != 0);
    CHECK((actor->flags & ENEMY_FLAG_REMOVED) != 0);
    CHECK(laser->cancelled == 0);
    CHECK(laser->state == LASER_REMOVED);
    EnemySetup_End();
}

TEST(wait_msg_goes_on_without_a_running_dialogue)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    const ECL_STEP step =
        EnemySetup_Exec(actor, ECL_OP_WAIT_MSG, nullptr, 0, 0);
    CHECK(step == ECL_STEP_NEXT);
    EnemySetup_End();
}
