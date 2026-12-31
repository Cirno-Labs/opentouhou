#include "tests/test.h"
#include "tests/th11/fakes/fake.h"
#include "tests/th11/th11_enemy_setup.h"
#include "th11/anm.h"
#include "th11/bullet_pool.h"
#include "th11/enemy/callbacks.h"
#include "th11/enemy/ecl/host.h"
#include "th11/enemy/pool.h"
#include "th11/frame_timer.h"
#include "th11/laser_pool.h"
#include "th11/player/character.h"

#include "core/math/common.h"

#include <math.h>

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

// Fires one still bullet of type and color at pos, facing angle, and
// returns it, or nullptr if none flies there.
static const BULLET *M_FireFacing(
    const int16_t type, const int16_t color, const VEC3 pos, const float angle)
{
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    shooter.pos = pos;
    shooter.aim = BULLET_AIM_FAN;
    shooter.type = type;
    shooter.color = color;
    shooter.speed1 = 0;
    shooter.angle1 = angle;
    shooter.flags = 0;
    shooter.bullet_sound = -1;
    BulletPool_FirePattern(&shooter);
    for (int32_t i = BULLET_COUNT - 1; i >= 0; i--) {
        const BULLET *const bullet = &g_BulletPool->bullets[i];
        if (bullet->state == BULLET_FLYING && bullet->pos.y == pos.y
            && bullet->type == type && bullet->color == color) {
            return bullet;
        }
    }
    return nullptr;
}

// Fires one still bullet of type and color at pos, facing angle 0, as
// M_FireFacing.
static const BULLET *M_FireColored(
    const int16_t type, const int16_t color, const VEC3 pos)
{
    return M_FireFacing(type, color, pos, 0.0f);
}

// Fires one still bullet of type and color 0 at pos, as M_FireColored.
static const BULLET *M_Fire(const int16_t type, const VEC3 pos)
{
    return M_FireColored(type, 0, pos);
}

// Counts the flying bullets at pos.
static int32_t M_CountAt(const VEC3 pos)
{
    int32_t count = 0;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &g_BulletPool->bullets[i];
        if (bullet->state == BULLET_FLYING && bullet->pos.x == pos.x
            && bullet->pos.y == pos.y) {
            count++;
        }
    }
    return count;
}

// Returns the first bullet type that bullet.anm script draws.
static int16_t M_TypeOfScript(const int32_t script)
{
    int16_t type = 0;
    while (type < BULLET_TYPE_COUNT && g_BulletTypes[type].script != script) {
        type++;
    }
    CHECK(type < BULLET_TYPE_COUNT);
    return type;
}

// Makes actor's shooter fire one still bullet of type 0 and color 0.
static void M_SetShooter(ENEMY *const actor, const int32_t index)
{
    BULLET_SHOOTER *const shooter = &actor->shooters[index];
    BulletPool_ResetShooter(shooter);
    shooter->aim = BULLET_AIM_FAN;
    shooter->type = 0;
    shooter->color = 0;
    shooter->speed1 = 0;
    shooter->angle1 = 0;
    shooter->flags = 0;
    shooter->bullet_sound = -1;
}

// Gives actor a beam at angle of length that clears color 5, firing every
// 60 frames, with the timer at frame.
static void M_SetBeam(
    ENEMY *const actor, const float angle, const float length,
    const int32_t frame)
{
    M_SetShooter(actor, 0);
    actor->int_vars[0] = 5;
    actor->int_vars[1] = 60;
    actor->float_vars[0] = angle;
    actor->float_vars[1] = length;
    FrameTimer_Set(&actor->timer, frame);
}

// Gives actor a reversal field of diameter 20 and speed 2 at its spawn
// position, and pulls the player in if pull is 1.
static void M_SetField(ENEMY *const actor, const int32_t pull)
{
    actor->int_vars[0] = pull;
    actor->float_vars[0] = 20.0f;
    actor->float_vars[3] = 2.0f;
}

TEST(reverse_hook_pulls_the_player_and_turns_the_script_34_bullets)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    const VEC3 center = actor->final.pos;
    PLAYER_MOVEMENT *const movement = &fake_PlayerState.movement;
    movement->pos = (VEC3) { center.x, center.y + 100.0f, 0.0f };
    movement->options[3].jump = false;
    // Types 1 and 2 are drawn by scripts 34 and 35.
    const VEC3 near = { center.x, center.y + 5.0f, 0.0f };
    const BULLET *const inside = M_Fire(1, near);
    CHECK(inside != nullptr);
    const VEC3 far = { center.x, center.y + 50.0f, 0.0f };
    const BULLET *const outside = M_Fire(1, far);
    CHECK(outside != nullptr);
    const VEC3 other_pos = { center.x, center.y + 4.0f, 0.0f };
    const BULLET *const other = M_Fire(2, other_pos);
    CHECK(other != nullptr);
    M_SetField(actor, 1);
    EnemySetup_Int(
        actor, ECL_OP_CALL_UPDATE_HOOK, ENEMY_UPDATE_REVERSE_BULLETS);
    CHECK_EQ_INT(movement->fixed_pos.y, (int32_t)((center.y + 98.0f) * 128.0f));
    EnemySetup_CheckFloat(movement->pos.y, center.y + 98.0f);
    CHECK(movement->options[3].jump);
    CHECK_EQ_INT(inside->state, BULLET_CANCELLED);
    CHECK_EQ_INT(outside->state, BULLET_FLYING);
    EnemySetup_CheckFloat(outside->speed, -2.0f);
    EnemySetup_CheckFloat(outside->velocity.x, -2.0f);
    CHECK_EQ_INT(other->state, BULLET_FLYING);
    EnemySetup_CheckFloat(other->speed, 0.0f);
    EnemySetup_End();
}

TEST(reverse_hook_leaves_the_player_when_pull_is_zero)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    const VEC3 center = actor->final.pos;
    PLAYER_MOVEMENT *const movement = &fake_PlayerState.movement;
    const VEC3 player = { center.x, center.y + 100.0f, 0.0f };
    movement->pos = player;
    movement->fixed_pos = (PLAYER_POINT) { 0, 0 };
    movement->options[3].jump = false;
    const VEC3 far = { center.x, center.y + 50.0f, 0.0f };
    const BULLET *const bullet = M_Fire(1, far);
    CHECK(bullet != nullptr);
    M_SetField(actor, 0);
    EnemySetup_Int(
        actor, ECL_OP_CALL_UPDATE_HOOK, ENEMY_UPDATE_REVERSE_BULLETS);
    CHECK(movement->pos.y == player.y);
    CHECK_EQ_INT(movement->fixed_pos.y, 0);
    CHECK(!movement->options[3].jump);
    EnemySetup_CheckFloat(bullet->speed, -2.0f);
    EnemySetup_End();
}

TEST(reverse_hook_compares_against_the_float_squared_radius)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    const VEC3 center = actor->final.pos;
    // At 5 + 2^-17 from the center, the squared distance rounds down in
    // float onto a quarter of the float squared diameter, so the bullet
    // sits on the edge and stays. In double it would be cancelled.
    const float offset = 5.0f + 0x1p-17f;
    const VEC3 edge = { center.x, center.y - offset, 0.0f };
    CHECK(center.y - edge.y == offset);
    const BULLET *const bullet = M_Fire(1, edge);
    CHECK(bullet != nullptr);
    M_SetField(actor, 0);
    actor->float_vars[0] = 2.0f * offset;
    CHECK(offset * offset < (double)offset * offset);
    EnemySetup_Int(
        actor, ECL_OP_CALL_UPDATE_HOOK, ENEMY_UPDATE_REVERSE_BULLETS);
    CHECK_EQ_INT(bullet->state, BULLET_FLYING);
    EnemySetup_End();
}

TEST(spawn_hook_hatches_an_enemy_on_each_seed_bullet)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    actor->int_vars[2] = 7;
    actor->float_vars[5] = 1.5f;
    const int16_t seed_type = M_TypeOfScript(64);
    const BULLET *const seed =
        M_Fire(seed_type, (VEC3) { 10.0f, 150.0f, 0.0f });
    const BULLET *const other = M_Fire(0, (VEC3) { 20.0f, 160.0f, 0.0f });
    CHECK(seed != nullptr && other != nullptr);
    const int32_t before = g_EnemyPool->count;
    EnemySetup_Int(
        actor, ECL_OP_CALL_UPDATE_HOOK, ENEMY_UPDATE_SPAWN_FROM_BULLETS);
    CHECK_EQ_INT(g_EnemyPool->count, before + 1);
    const ENEMY *const hatched = g_EnemyPool->last;
    CHECK(hatched != nullptr);
    EnemySetup_CheckFloat(hatched->abs.pos.x, 10.0f);
    EnemySetup_CheckFloat(hatched->abs.pos.y, 150.0f);
    CHECK_EQ_INT(hatched->life, 10);
    CHECK_EQ_INT(hatched->score, 10);
    CHECK_EQ_INT(hatched->drops.main, -2);
    CHECK_EQ_INT(hatched->int_vars[2], 7);
    EnemySetup_CheckFloat(hatched->float_vars[5], 1.5f);
    EnemySetup_End();
}

TEST(beam_hook_fires_from_its_end_and_clears_its_color_on_it)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    const VEC3 center = actor->final.pos;
    fake_PlayerState.movement.pos = (VEC3) { 0.0f, 400.0f, 0.0f };
    M_SetBeam(actor, 0.0f, 100.0f, 120);
    const VEC3 on_pos = { center.x + 50.0f, center.y, 0.0f };
    const BULLET *const on = M_FireColored(0, 5, on_pos);
    const VEC3 behind_pos = { center.x - 50.0f, center.y + 1.0f, 0.0f };
    const BULLET *const behind = M_FireColored(0, 5, behind_pos);
    const VEC3 other_pos = { center.x + 60.0f, center.y + 2.0f, 0.0f };
    const BULLET *const other = M_FireColored(0, 0, other_pos);
    CHECK(on != nullptr && behind != nullptr && other != nullptr);
    EnemySetup_Int(actor, ECL_OP_CALL_UPDATE_HOOK, ENEMY_UPDATE_BEAM_FIELD);
    const VEC3 end = { center.x + 100.0f, center.y, center.z };
    EnemySetup_CheckFloat(actor->shooters[0].pos.x, end.x);
    EnemySetup_CheckFloat(actor->shooters[0].pos.y, end.y);
    CHECK_EQ_INT(M_CountAt(end), 1);
    CHECK(on->state != BULLET_FLYING);
    CHECK_EQ_INT(behind->state, BULLET_FLYING);
    CHECK_EQ_INT(other->state, BULLET_FLYING);
    EnemySetup_End();
}

TEST(beam_hook_stops_at_the_edge_and_fires_more_near_the_player)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    const VEC3 center = actor->final.pos;
    const VEC3 end = { center.x + 184.0f, center.y, center.z };
    M_SetBeam(actor, 0.0f, 300.0f, 64);
    fake_PlayerState.movement.pos = (VEC3) { end.x, end.y + 10.0f, 0.0f };
    EnemySetup_Int(actor, ECL_OP_CALL_UPDATE_HOOK, ENEMY_UPDATE_BEAM_FIELD);
    EnemySetup_CheckFloat(actor->shooters[0].pos.x, end.x);
    CHECK_EQ_INT(M_CountAt(end), 0);
    FrameTimer_Set(&actor->timer, 63);
    EnemySetup_Int(actor, ECL_OP_CALL_UPDATE_HOOK, ENEMY_UPDATE_BEAM_FIELD);
    CHECK_EQ_INT(M_CountAt(end), 1);
    fake_PlayerState.movement.pos = (VEC3) { end.x, end.y + 30.0f, 0.0f };
    FrameTimer_Set(&actor->timer, 66);
    EnemySetup_Int(actor, ECL_OP_CALL_UPDATE_HOOK, ENEMY_UPDATE_BEAM_FIELD);
    CHECK_EQ_INT(M_CountAt(end), 1);
    EnemySetup_End();
}

// Checks that actual is within a hundredth of expected.
static void M_CheckNear(const float actual, const float expected)
{
    CHECK(fabsf(actual - expected) < 0.01f);
}

TEST(beam_hook_stops_at_the_left_edge)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    const VEC3 center = actor->final.pos;
    M_SetBeam(actor, MATH_PI, 300.0f, 1);
    EnemySetup_Int(actor, ECL_OP_CALL_UPDATE_HOOK, ENEMY_UPDATE_BEAM_FIELD);
    M_CheckNear(actor->shooters[0].pos.x, center.x - 184.0f);
    M_CheckNear(actor->shooters[0].pos.y, center.y);
    EnemySetup_End();
}

TEST(beam_hook_stops_at_the_bottom_by_the_reach_from_the_middle)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    const VEC3 center = actor->final.pos;
    M_SetBeam(actor, MATH_HALF_PI, 400.0f, 1);
    EnemySetup_Int(actor, ECL_OP_CALL_UPDATE_HOOK, ENEMY_UPDATE_BEAM_FIELD);
    // The reach is 432 - 224 whatever the enemy's height.
    M_CheckNear(actor->shooters[0].pos.x, center.x);
    M_CheckNear(actor->shooters[0].pos.y, center.y + 208.0f);
    EnemySetup_End();
}

TEST(relay_hook_fires_from_each_relay_bullet_on_its_period)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    M_SetShooter(actor, 1);
    actor->shot_offsets[1] = (VEC2) { 5.0f, -5.0f };
    actor->int_vars[1] = 4;
    const BULLET *const relay =
        M_Fire(M_TypeOfScript(191), (VEC3) { 30.0f, 120.0f, 0.0f });
    const BULLET *const plain = M_Fire(0, (VEC3) { 60.0f, 140.0f, 0.0f });
    CHECK(relay != nullptr && plain != nullptr);
    FrameTimer_Set(&actor->timer, 9);
    EnemySetup_Int(actor, ECL_OP_CALL_UPDATE_HOOK, ENEMY_UPDATE_RELAY_FIELD);
    CHECK_EQ_INT(M_CountAt((VEC3) { 35.0f, 115.0f, 0.0f }), 0);
    FrameTimer_Set(&actor->timer, 8);
    EnemySetup_Int(actor, ECL_OP_CALL_UPDATE_HOOK, ENEMY_UPDATE_RELAY_FIELD);
    CHECK_EQ_INT(M_CountAt((VEC3) { 35.0f, 115.0f, 0.0f }), 1);
    CHECK_EQ_INT(M_CountAt((VEC3) { 65.0f, 135.0f, 0.0f }), 0);
    EnemySetup_End();
}

TEST(queue_and_run_field_event_ids_have_hooks)
{
    CHECK(EnemyCallbacks_GetUpdate(ENEMY_UPDATE_QUEUE_FIELD_EVENT) != nullptr);
    CHECK(EnemyCallbacks_GetUpdate(ENEMY_UPDATE_RUN_FIELD_EVENT) != nullptr);
}

TEST(radial_hook_converts_inside_the_ripple_and_back_outside)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    const VEC3 center = actor->final.pos;
    actor->ripple.radius = 132.0f;
    const VEC3 near_pos = { center.x + 50.0f, center.y, 0.0f };
    const BULLET *const near = M_FireColored(0, 6, near_pos);
    const VEC3 far_pos = { center.x, center.y + 150.0f, 0.0f };
    const BULLET *const far = M_FireColored(0, 3, far_pos);
    CHECK(near != nullptr && far != nullptr);
    EnemySetup_Int(
        actor, ECL_OP_CALL_UPDATE_HOOK, ENEMY_UPDATE_RADIAL_CONVERSION);
    CHECK(near->converted);
    CHECK_EQ_INT(near->type, 28);
    CHECK_EQ_INT(near->color, 1);
    const double field_size = g_BulletTypes[28].hitbox_size;
    EnemySetup_CheckFloat(
        near->hitbox_size.x, (float)(field_size * (double)1.2f));
    CHECK_EQ_INT(near->sprite.pending_interrupt, 2);
    CHECK(!far->converted);
    CHECK_EQ_INT(far->type, 0);
    actor->ripple.radius = 40.0f;
    EnemySetup_Int(
        actor, ECL_OP_CALL_UPDATE_HOOK, ENEMY_UPDATE_RADIAL_CONVERSION);
    CHECK(!near->converted);
    CHECK_EQ_INT(near->type, 1);
    CHECK_EQ_INT(near->color, 6);
    EnemySetup_CheckFloat(near->hitbox_size.x, g_BulletTypes[1].hitbox_size);
    EnemySetup_End();
}

TEST(angular_hook_converts_along_the_angle_of_each_color_group)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    actor->float_vars[0] = 0.0f;
    actor->float_vars[1] = 1.0f;
    actor->float_vars[2] = 0.5f;
    const VEC3 center = actor->final.pos;
    const VEC3 paired_pos = { center.x, center.y + 10.0f, 0.0f };
    const BULLET *const paired = M_FireColored(0, 1, paired_pos);
    const VEC3 other_pos = { center.x, center.y + 20.0f, 0.0f };
    const BULLET *const other = M_FireColored(5, 2, other_pos);
    CHECK(paired != nullptr && other != nullptr);
    EnemySetup_Int(
        actor, ECL_OP_CALL_UPDATE_HOOK, ENEMY_UPDATE_ANGULAR_CONVERSION);
    CHECK(paired->converted);
    CHECK_EQ_INT(paired->type, 28);
    CHECK_EQ_INT(paired->color, 1);
    const double field_size = g_BulletTypes[28].hitbox_size;
    EnemySetup_CheckFloat(
        paired->hitbox_size.x, (float)(field_size * (double)1.6f));
    // The bullet that stays still takes type 0.
    CHECK(!other->converted);
    CHECK_EQ_INT(other->type, 0);
    CHECK_EQ_INT(other->color, 2);
    actor->float_vars[0] = 2.0f;
    EnemySetup_Int(
        actor, ECL_OP_CALL_UPDATE_HOOK, ENEMY_UPDATE_ANGULAR_CONVERSION);
    CHECK(!paired->converted);
    CHECK_EQ_INT(paired->type, 1);
    CHECK_EQ_INT(paired->color, 6);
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

TEST(angular_hook_wraps_the_distance_across_pi)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    actor->float_vars[0] = 3.0f;
    actor->float_vars[1] = 0.0f;
    actor->float_vars[2] = 0.5f;
    const VEC3 center = actor->final.pos;
    const VEC3 pos = { center.x, center.y + 10.0f, 0.0f };
    const BULLET *const paired = M_FireFacing(0, 6, pos, -3.0f);
    CHECK(paired != nullptr);
    EnemySetup_CheckFloat(paired->angle, -3.0f);
    // -3 lies 2 pi - 6, about 0.28, from 3: within the width.
    EnemySetup_Int(
        actor, ECL_OP_CALL_UPDATE_HOOK, ENEMY_UPDATE_ANGULAR_CONVERSION);
    CHECK(paired->converted);
    CHECK_EQ_INT(paired->color, 1);
    EnemySetup_End();
}
