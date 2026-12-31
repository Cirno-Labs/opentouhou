#include "tests/test.h"
#include "tests/th11/fakes/fake.h"
#include "tests/th11/th11_enemy_setup.h"
#include "th11/anm.h"
#include "th11/enemy/callbacks.h"
#include "th11/enemy/ecl/host.h"
#include "th11/enemy/pool.h"
#include "th11/frame_timer.h"
#include "th11/laser_pool.h"
#include "th11/player/character.h"

#include "core/math/common.h"

static ENEMY *M_Marked(void)
{
    ENEMY *const enemy = EnemySetup_Spawn();
    enemy->flags |= ENEMY_FLAG_MARKED;
    return enemy;
}

// Gives enemy a sprite whose rotation and scale make an arc of radius 32
// with every sample at angle 0.
static ANM_VM *M_Arc(ENEMY *const enemy)
{
    ECL_ARG sprite[] = { { .i = 0 }, { .i = 0 } };
    EnemySetup_Int(enemy, ECL_OP_SELECT_ANM, 1);
    EnemySetup_Exec(enemy, ECL_OP_SET_SPRITE, sprite, 2, 0);
    ANM_VM *const vm = Anm_Find(enemy->sprites[0]);
    CHECK(vm != nullptr);
    vm->rotation = (VEC3) { 0.0f, 0.0f, 0.0f };
    vm->scale_y = 32.0f;
    enemy->max_life = 100;
    return vm;
}

TEST(call_update_hook_kills_the_marked_enemies)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    ENEMY *const marked = M_Marked();
    ENEMY *const scaled = M_Marked();
    scaled->scaled_damage = true;
    scaled->scaled_life = 700;
    scaled->life_baseline = 50;
    EnemySetup_Int(actor, ECL_OP_CALL_UPDATE_HOOK, ENEMY_UPDATE_DAMAGE_MARKED);
    CHECK_EQ_INT(actor->life, 100);
    CHECK_EQ_INT(marked->life, 100 - 99999);
    CHECK_EQ_INT(scaled->scaled_life, 700 - 99999);
    CHECK_EQ_INT(scaled->life, (700 - 99999 - 350) / 7 + 50);
    CHECK(actor->update_hook == nullptr);
    EnemySetup_End();
}

TEST(call_update_hook_activates_the_marked_enemies)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    ENEMY *const marked = M_Marked();
    EnemySetup_Int(
        actor, ECL_OP_CALL_UPDATE_HOOK, ENEMY_UPDATE_ACTIVATE_MARKED);
    CHECK_EQ_INT(actor->int_vars[1], 0);
    CHECK_EQ_INT(marked->int_vars[1], 1);
    EnemySetup_End();
}

TEST(update_hook_runs_each_frame_until_cleared)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    ENEMY *const marked = M_Marked();
    EnemySetup_Int(actor, ECL_OP_SET_UPDATE_HOOK, ENEMY_UPDATE_RELEASE_MARKED);
    CHECK((marked->flags & ENEMY_FLAG_MARKED) != 0);
    EnemySetup_Run(2);
    CHECK((marked->flags & ENEMY_FLAG_MARKED) == 0);
    CHECK((marked->flags & ENEMY_FLAG_SWEPT) != 0);
    EnemySetup_Int(actor, ECL_OP_SET_UPDATE_HOOK, ENEMY_UPDATE_NONE);
    CHECK(actor->update_hook == nullptr);
    EnemySetup_End();
}

TEST(release_hook_hands_the_marked_enemies_to_the_sweep)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    ENEMY *const marked = M_Marked();
    EnemySetup_Int(actor, ECL_OP_CALL_UPDATE_HOOK, ENEMY_UPDATE_RELEASE_MARKED);
    CHECK((marked->flags & ENEMY_FLAG_MARKED) == 0);
    CHECK((marked->flags & ENEMY_FLAG_SWEPT) != 0);
    CHECK((actor->flags & ENEMY_FLAG_SWEPT) == 0);
    EnemySetup_End();
}

TEST(aim_hook_turns_the_waiting_beams_by_the_first_float_var)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    const LASER_SPAWN spawn = {
        .kind = LASER_BEAM,
        .pos = { 0, 100, 0 },
        .angle = 0.25f,
        .length = 64,
        .max_length = 64,
        .width = 8,
        .wait_frames = 200,
        .grow_frames = 2,
        .hold_frames = 3,
        .shrink_frames = 2,
        .sound = -1,
        .command_sound = -1,
    };
    LASER *const beam = LaserPool_Find(LaserPool_Spawn(&spawn));
    CHECK(beam != nullptr);
    actor->float_vars[0] = 0.05f;
    EnemySetup_Int(
        actor, ECL_OP_CALL_UPDATE_HOOK, ENEMY_UPDATE_AIM_WAITING_LASERS);
    EnemySetup_CheckFloat(beam->spawn.angle, 0.25f - 0.05f);
    EnemySetup_End();
}

TEST(arc_damage_widens_with_life_and_caps_the_sum)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    ANM_VM *const vm = M_Arc(actor);
    actor->life = 50;
    EnemySetup_Int(actor, ECL_OP_SET_DAMAGE_HOOK, ENEMY_DAMAGE_ARC);
    PLAYER_SHOTS *const shots = &fake_PlayerState.shots;
    // The circle hits on frames whose lifetime is not a multiple of 4.
    Player_AddDamageCircle(shots, actor->final.pos, 100.0f, 0.0f, 61, 10);
    FrameTimer_Set(&fake_PlayerState.state_timer, 1);
    // 31 samples of 10 sum to 310, which the cap brings to 79.
    CHECK_EQ_INT(actor->damage_hook(actor), 79);
    const double span = 50 * (double)MATH_PI_RATIO(15, 8) / 100;
    EnemySetup_CheckFloat(
        vm->rotation.x, (float)(span + (double)MATH_PI_RATIO(1, 8)));
    CHECK(vm->rotation_changed);
    EnemySetup_Int(actor, ECL_OP_SET_DAMAGE_HOOK, ENEMY_DAMAGE_NONE);
    CHECK(actor->damage_hook == nullptr);
    EnemySetup_End();
}

TEST(arc_contact_hits_a_player_inside_the_boxes)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    M_Arc(actor);
    EnemySetup_Int(actor, ECL_OP_SET_CONTACT_HOOK, ENEMY_CONTACT_ARC);
    fake_PlayerState.half_size = (VEC3) { 1.0f, 1.0f, 0.0f };
    // At full life each box is 12 across the arc and 20 along it.
    fake_PlayerState.movement.pos = (VEC3) { 32.0f, 112.0f, 0.0f };
    actor->contact_hook(actor);
    CHECK_EQ_INT(fake_Player.hits, 0);
    fake_PlayerState.movement.pos = (VEC3) { 32.0f, 108.0f, 0.0f };
    actor->contact_hook(actor);
    CHECK_EQ_INT(fake_Player.hits, 32);
    EnemySetup_End();
}
