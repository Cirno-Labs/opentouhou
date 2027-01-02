#include "tests/test.h"
#include "tests/th11/fakes/fake.h"
#include "tests/th11/th11_enemy_setup.h"
#include "th11/angle.h"
#include "th11/anm.h"
#include "th11/chain.h"
#include "th11/enemy/ecl/host.h"
#include "th11/enemy/ecl/vars.h"
#include "th11/enemy/pool.h"
#include "th11/frame_timer.h"
#include "th11/game_time.h"
#include "th11/gui/state.h"
#include "th11/item_pool.h"
#include "th11/random.h"
#include "th11/session.h"
#include "th11/spell_card.h"

#include "core/math/common.h"
#include "core/math/x87.h"

#include <limits.h>
#include <string.h>

static PLAYER *const m_Player = &fake_PlayerState;
static PLAYER_MOVEMENT *const m_Movement = &fake_PlayerState.movement;
static PLAYER_SHOTS *const m_Shots = &fake_PlayerState.shots;
static CHAIN_ELEM m_Before;
static CHAIN_ELEM m_After;
static int32_t m_FramesBefore;
static int32_t m_FramesAfter;

// Starts pair over frames in mode, as the move instructions do.
static void M_StartPair(
    ENEMY_PAIR *const pair, const VEC2 start, const VEC2 goal,
    const int32_t frames, const int32_t mode)
{
    memset(pair, 0, sizeof(*pair));
    pair->start = start;
    pair->goal = goal;
    pair->end_time = frames;
    pair->mode = mode;
}

static CHAIN_STATUS M_ObserveBefore(void *const arg)
{
    m_FramesBefore = g_EnemyPool->frames.current;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_ObserveAfter(void *const arg)
{
    m_FramesAfter = g_EnemyPool->frames.current;
    return CHAIN_CONTINUE;
}

TEST(registration_owns_stage_and_both_callbacks_start_disabled)
{
    EnemySetup_Begin();
    CHECK_EQ_INT(EnemyEcl_GetSubCount(), 4);
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->frames.current, 0);
    Chain_InitElem(&m_Before, M_ObserveBefore, nullptr);
    Chain_InitElem(&m_After, M_ObserveAfter, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&m_Before, 17)));
    CHECK(Result_Ignore(Chain_AddCalc(&m_After, 19)));
    EnemySetup_Run(1);
    CHECK_EQ_INT(m_FramesBefore, 0);
    CHECK_EQ_INT(m_FramesAfter, 1);
    Chain_SetPaused(true);
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->frames.current, 1);
    Chain_RunDraw();
    CHECK_EQ_INT(g_EnemyPool->frames.current, 1);
    Chain_SetPaused(false);
    EnemyPool_SetEnabled(false);
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->frames.current, 1);
    EnemySetup_End();
}

TEST(a_missing_program_leaves_no_owned_state)
{
    EnemySetup_Begin();
    EnemyPool_Remove();
    CHECK(!Result_Ignore(EnemyPool_Register(2)));
    CHECK(Anm_GetFile(ECL_ANM_SLOT_FIRST_LISTED) == nullptr);
    CHECK(!Result_Ignore(EnemyPool_Register(8)));
    CHECK_EQ_INT(EnemyEcl_GetSubCount(), 0);
    EnemyPool_Remove();
    EnemySetup_End();
}

TEST(spawn_runs_its_first_frame_before_linking_and_copies_the_variables)
{
    const TH11_ECL_INSTR initial[] = {
        {
            .opcode = ECL_OP_PUSH_INT,
            .param_mask = 1,
            .arg_count = 1,
            .word_count = 1,
            .words = { {
                .i = -9946,
            }, },
        },
        {
            .opcode = ECL_OP_POP_INT,
            .param_mask = 1,
            .arg_count = 1,
            .word_count = 1,
            .words = { {
                .i = -9985,
            }, },
        },
    };
    EnemySetup_BeginWith(initial, 2);
    ENEMY_SPAWN spawn = {
        .pos = { 3, 100, 0 },
        .life = 1000,
        .mirrored = true,
    };
    for (int32_t i = 0; i < 4; i++) {
        spawn.int_vars[i] = 100 + i;
    }
    for (int32_t i = 0; i < 8; i++) {
        spawn.float_vars[i] = 200.5f + (float)i;
    }
    ENEMY *const first = EnemyPool_Spawn(&spawn, EnemyEcl_FindSub("main"));
    ENEMY *const second = EnemyPool_Spawn(&spawn, EnemyEcl_FindSub("main"));
    CHECK_EQ_INT(first->int_vars[0], 0);
    CHECK_EQ_INT(second->int_vars[0], 1);
    CHECK_EQ_INT(first->timer.current, 1);
    CHECK_EQ_INT(first->invulnerable_timer.current, 1);
    CHECK(
        (first->flags
         & (ENEMY_FLAG_MIRRORED | ENEMY_FLAG_STRONG | ENEMY_FLAG_TICKED))
        == (ENEMY_FLAG_MIRRORED | ENEMY_FLAG_STRONG | ENEMY_FLAG_TICKED));
    CHECK(first->next == second && second->previous == first);
    CHECK(first->target.next == &second->target);
    CHECK(first->target.pos == &first->final.pos);
    CHECK_EQ_INT(first->death_sound, 2);
    CHECK_EQ_INT(second->death_sound, 3);
    CHECK_EQ_INT(g_EnemyPool->spawned, 2);
    for (int32_t i = 1; i < 4; i++) {
        CHECK_EQ_INT(first->int_vars[i], 100 + i);
    }
    for (int32_t i = 0; i < 8; i++) {
        EnemySetup_CheckFloat(first->float_vars[i], 200.5f + (float)i);
    }
    EnemySetup_Run(1);
    CHECK_EQ_INT(first->timer.current, 1);
    EnemySetup_Run(1);
    CHECK_EQ_INT(first->timer.current, 2);
    EnemySetup_End();
}

TEST(factory_retains_an_actor_whose_immediate_script_ends)
{
    const TH11_ECL_INSTR initial[] = { { .opcode = ECL_OP_DELETE } };
    EnemySetup_BeginWith(initial, 1);
    ENEMY *const enemy = EnemySetup_Spawn();
    CHECK_EQ_INT(g_EnemyPool->count, 1);
    CHECK_EQ_INT(enemy->timer.current, 0);
    EnemySetup_Run(1);
    CHECK_EQ_INT(g_EnemyPool->count, 1);
    EnemySetup_Run(1);
    CHECK_EQ_INT(g_EnemyPool->count, 0);
    CHECK(g_EnemyPool->first == nullptr && g_EnemyPool->last == nullptr);
    EnemySetup_End();
}

static bool M_SlowDown(ENEMY *)
{
    GameTime_SlowDown(0.5f);
    return false;
}

TEST(timers_tick_at_a_slowdown_that_starts_in_the_same_update)
{
    EnemySetup_Begin();
    ENEMY *const enemy = EnemySetup_Spawn();
    FrameTimer_Set(&enemy->timer, 4);
    FrameTimer_Set(&enemy->invulnerable_timer, 10);
    FrameTimer_Set(&enemy->contact_timer, 10);
    enemy->update_hook = M_SlowDown;
    // Spawning ran the first update, so the second runs the hook, which
    // halves the speed before the timers tick.
    EnemySetup_Run(2);
    CHECK_EQ_INT(enemy->timer.current, 4);
    EnemySetup_CheckFloat(enemy->timer.elapsed, 4.5f);
    EnemySetup_CheckFloat(enemy->invulnerable_timer.elapsed, 9.5f);
    EnemySetup_CheckFloat(enemy->contact_timer.elapsed, 9.5f);
    EnemySetup_End();
}

TEST(kill_group_keeps_marked_enemies_unless_swept_and_ticks_pool_frames)
{
    EnemySetup_Begin();
    ENEMY *const ordinary = EnemySetup_Spawn();
    ENEMY *const kept = EnemySetup_Spawn();
    ENEMY *const forced = EnemySetup_Spawn();
    ENEMY *const other = EnemySetup_Spawn();
    ordinary->group = kept->group = forced->group = 7;
    kept->flags |= ENEMY_FLAG_MARKED;
    forced->flags |= ENEMY_FLAG_MARKED | ENEMY_FLAG_SWEPT;
    other->group = 8;
    EnemyPool_KillGroup(7);
    CHECK((ordinary->flags & ENEMY_FLAG_REMOVED) != 0);
    CHECK((kept->flags & ENEMY_FLAG_REMOVED) == 0);
    CHECK((forced->flags & ENEMY_FLAG_REMOVED) != 0);
    CHECK((other->flags & ENEMY_FLAG_REMOVED) == 0);
    CHECK_EQ_INT(g_EnemyPool->frames.current, 1);
    EnemySetup_Run(1);
    CHECK_EQ_INT(g_EnemyPool->count, 2);
    CHECK(g_EnemyPool->first == kept && kept->next == other);
    CHECK(other->previous == kept);
    EnemySetup_End();
}

TEST(host_points_at_every_writable_variable_in_place)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    ENEMY *const boss = EnemySetup_Spawn();
    EnemyPool_AssignBoss(0, boss);
    for (int32_t i = 0; i < 4; i++) {
        CHECK(
            EnemyEcl_GlobalIntPointer(actor, -9985 + i) == &actor->int_vars[i]);
        CHECK(
            EnemyEcl_GlobalIntPointer(actor, -9943 + i) == &boss->int_vars[i]);
        *actor->host.int_pointer(actor, -9985 + i) = 20 + i;
        *actor->host.int_pointer(actor, -9943 + i) = 40 + i;
        CHECK_EQ_INT(actor->host.read_int(actor, -9985 + i), 20 + i);
        EnemySetup_CheckFloat(
            actor->host.read_float(actor, -9943 + i), (float)(40 + i));
    }
    for (int32_t i = 0; i < 3; i++) {
        CHECK(
            EnemyEcl_GlobalIntPointer(actor, -9949 + i)
            == &actor->pool->int_vars[i]);
        *actor->host.int_pointer(actor, -9949 + i) = 60 + i;
        CHECK_EQ_INT(actor->host.read_int(actor, -9949 + i), 60 + i);
        EnemySetup_CheckFloat(
            actor->host.read_float(actor, -9949 + i), (float)(60 + i));
    }
    for (int32_t i = 0; i < 8; i++) {
        const int32_t reference = i < 4 ? -9981 + i : -9939 + i;
        CHECK(
            EnemyEcl_GlobalFloatPointer(actor, reference)
            == &actor->float_vars[i]);
        *actor->host.float_pointer(actor, reference) = 80.5f + (float)i;
        EnemySetup_CheckFloat(
            actor->host.read_float(actor, reference), 80.5f + (float)i);
        CHECK_EQ_INT(actor->host.read_int(actor, reference), 80 + i);
    }
    for (int32_t i = 0; i < 4; i++) {
        CHECK(
            EnemyEcl_GlobalFloatPointer(actor, -9939 + i)
            == &boss->float_vars[i]);
        *actor->host.float_pointer(actor, -9939 + i) = 100.5f + (float)i;
        CHECK_EQ_INT(actor->host.read_int(actor, -9939 + i), 100 + i);
    }
    CHECK(actor->host.int_pointer(actor, -9997) == nullptr);
    CHECK(actor->host.float_pointer(actor, -9997) == nullptr);
    EnemySetup_End();
}

TEST(global_rng_uses_gameplay_stream_and_preserves_full_unsigned_word_casts)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    RANDOM_STATE state = *g_Random;
    const uint32_t effects = g_EffectRandom->generated;
    CHECK_EQ_INT(
        actor->host.read_int(actor, -10000), (int32_t)RandomState_U32(&state));
    EnemySetup_CheckFloat(
        actor->host.read_float(actor, -10000), (float)RandomState_U32(&state));
    CHECK_EQ_INT(
        actor->host.read_int(actor, -9999), X87_Ftol(RandomState_F32(&state)));
    EnemySetup_CheckFloat(
        actor->host.read_float(actor, -9999), RandomState_F32(&state));
    CHECK_EQ_INT(
        actor->host.read_int(actor, -9987),
        X87_Ftol(RandomState_F32Signed(&state)));
    EnemySetup_CheckFloat(
        actor->host.read_float(actor, -9987), RandomState_F32Signed(&state));
    const float angle =
        (float)(RandomState_F32Signed(&state) * (double)MATH_PI);
    EnemySetup_CheckFloat(actor->host.read_float(actor, -9998), angle);
    CHECK_EQ_INT(g_Random->generated, state.generated);
    CHECK_EQ_INT(g_Random->seed, state.seed);
    CHECK_EQ_INT(g_EffectRandom->generated, effects);
    EnemySetup_End();
}

TEST(variables_read_frame_fractions_difficulty_and_distance)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    actor->timer.elapsed = 3.75f;
    actor->timer.current = 3;
    actor->flags |= ENEMY_FLAG_TIMED_OUT;
    actor->final.pos = (VEC3) { 0, 396, 0 };
    actor->final.velocity = (VEC3) { 1, 1, 0 };
    CHECK_EQ_INT(actor->host.read_int(actor, -9988), 3);
    EnemySetup_CheckFloat(actor->host.read_float(actor, -9988), 3.75f);
    CHECK_EQ_INT(actor->host.read_int(actor, -9986), 1);
    EnemySetup_CheckFloat(actor->host.read_float(actor, -9944), 4);
    EnemySetup_CheckFloat(
        actor->host.read_float(actor, -9958), X87_Atan2(1, 1));
    EnemySetup_CheckFloat(
        actor->host.read_float(actor, -9989), X87_Atan2(4, 0));
    Session_AddRank(-700);
    CHECK_EQ_INT(actor->host.read_int(actor, -9960), g_Session->rank);
    Session_SetCharacter(CHARACTER_MARISA);
    Session_SetPartner(2);
    CHECK_EQ_INT(actor->host.read_int(actor, -9945), 5);
    for (int32_t difficulty = 0; difficulty < 5; difficulty++) {
        Session_SetDifficulty(difficulty);
        CHECK_EQ_INT(actor->host.read_int(actor, -9959), difficulty);
        for (int32_t i = 0; i < 4; i++) {
            CHECK_EQ_INT(
                actor->host.read_int(actor, -9953 + i), difficulty == i);
        }
    }
    EnemySetup_End();
}

TEST(orbit_pair_eases_keep_their_modes_and_timer_end)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    EnemySetup_Run(1);
    ENEMY_PAIR *const pair = &actor->pairs[ENEMY_PAIR_ABS_ORBIT];
    M_StartPair(pair, (VEC2) { 2, 4 }, (VEC2) { 3, 5 }, 2, ANM_EASE_ADD);
    EnemySetup_Run(1);
    EnemySetup_CheckFloat(actor->abs.radius, 5);
    EnemySetup_CheckFloat(actor->abs.radius_step, 9);
    EnemySetup_Run(1);
    EnemySetup_CheckFloat(actor->abs.radius, 5);
    CHECK_EQ_INT(pair->end_time, 0);
    M_StartPair(pair, (VEC2) { 2, 4 }, (VEC2) { 3, 5 }, 3, ANM_EASE_ACCELERATE);
    pair->velocity = (VEC2) { 1, 2 };
    EnemySetup_Run(1);
    EnemySetup_CheckFloat(actor->abs.radius, 3);
    EnemySetup_Run(1);
    EnemySetup_CheckFloat(actor->abs.radius, 7);
    EnemySetup_Run(1);
    EnemySetup_CheckFloat(actor->abs.radius, 3);
    M_StartPair(pair, (VEC2) { 0, 0 }, (VEC2) { 8, 16 }, 2, ANM_EASE_LINEAR);
    EnemySetup_Run(1);
    EnemySetup_CheckFloat(actor->abs.radius, 4);
    EnemySetup_CheckFloat(actor->abs.radius_step, 8);
    EnemySetup_End();
}

TEST(normal_damage_reads_player_shots_and_needs_a_special_during_bombs)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    actor->invulnerable_timer.current = 0;
    fake_BombState.running = true;
    fake_Bomb.damage = 14;
    EnemySetup_Run(2);
    CHECK_EQ_INT(fake_Bomb.damage_calls, 1);
    CHECK_EQ_INT(actor->life, 86);
    EnemySetup_CheckFloat(fake_Bomb.last_damage_size.x, 24);
    EnemySetup_CheckFloat(fake_Bomb.last_damage_size.y, 24);
    CHECK((actor->flags & ENEMY_FLAG_HIT) != 0);
    m_Player->state_timer.previous = m_Player->state_timer.current;
    EnemySetup_Run(1);
    CHECK_EQ_INT(fake_Bomb.damage_calls, 1);
    CHECK_EQ_INT(actor->life, 86);
    EnemySetup_End();
}

TEST(player_mode_division_is_distinct_from_invulnerability_status)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    actor->invulnerable_timer.current = 0;
    fake_BombState.running = true;
    m_Player->mode = PLAYER_MODE_DYING;
    m_Player->invulnerable_timer.current = 99;
    fake_Bomb.damage = 14;
    EnemySetup_Run(2);
    CHECK_EQ_INT(actor->life, 98);
    m_Player->mode = PLAYER_MODE_ALIVE;
    EnemySetup_Run(1);
    CHECK_EQ_INT(actor->life, 84);
    m_Player->mode = PLAYER_MODE_RESPAWNING;
    EnemySetup_Run(1);
    CHECK_EQ_INT(actor->life, 82);
    EnemySetup_End();
}

TEST(invincibility_and_invulnerability_still_sample_shots_but_no_hit_does_not)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    fake_BombState.running = true;
    fake_Bomb.damage = 14;
    actor->flags |= ENEMY_FLAG_INVINCIBLE;
    EnemySetup_Run(2);
    CHECK_EQ_INT(actor->life, 100);
    CHECK_EQ_INT(fake_Bomb.damage_calls, 1);
    actor->flags &= ~(uint32_t)ENEMY_FLAG_INVINCIBLE;
    FrameTimer_Set(&actor->invulnerable_timer, 3);
    EnemySetup_Run(1);
    CHECK_EQ_INT(actor->life, 100);
    CHECK_EQ_INT(fake_Bomb.damage_calls, 2);
    actor->flags |= ENEMY_FLAG_NO_HIT;
    EnemySetup_Run(1);
    CHECK_EQ_INT(fake_Bomb.damage_calls, 2);
    CHECK_EQ_INT(actor->invulnerable_timer.current, 1);
    EnemySetup_End();
}

TEST(homing_shots_aim_at_the_enemies_in_spawn_order)
{
    EnemySetup_Begin();
    CHECK(EnemyPool_GetTargets() == nullptr);
    ENEMY *const first = EnemySetup_Spawn();
    ENEMY *const second = EnemySetup_Spawn();
    ENEMY *const third = EnemySetup_Spawn();
    const PLAYER_TARGET *const targets = EnemyPool_GetTargets();
    CHECK(targets == &first->target);
    CHECK(targets->next == &second->target);
    CHECK(targets->next->next == &third->target);
    CHECK(targets->pos == &first->final.pos);
    second->group = 7;
    EnemyPool_KillGroup(7);
    EnemySetup_Run(1);
    CHECK(EnemyPool_GetTargets() == &first->target);
    CHECK(first->target.next == &third->target);
    CHECK(third->target.next == nullptr);
    EnemySetup_End();
}

TEST(damage_regions_lower_life_and_clear_targets_before_death)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    actor->invulnerable_timer.current = 0;
    actor->life = 10;
    actor->death_script = -1;
    m_Shots->tracked = &actor->target;
    m_Shots->tracking_locked = true;
    m_Shots->bullets[3].target = &actor->target;
    Player_AddDamageCircle(m_Shots, actor->final.pos, 30, 0, 20, 14);
    m_Shots->damage_sources[0].lifetime.previous =
        m_Shots->damage_sources[0].lifetime.current;
    const int32_t score = g_Session->score.value;
    EnemySetup_Run(2);
    CHECK_EQ_INT(g_EnemyPool->count, 0);
    CHECK(m_Shots->tracked == nullptr && m_Shots->bullets[3].target == nullptr);
    CHECK(!m_Shots->tracking_locked);
    CHECK(g_Session->score.value >= score + 100);
    EnemySetup_End();
}

TEST(scaled_life_subtracts_above_the_baseline_with_signed_division)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    actor->life = 1000;
    actor->scaled_life = 7000;
    actor->scaled_damage = true;
    actor->life_baseline = 900;
    actor->invulnerable_timer.current = 0;
    actor->interrupts[0] = (ENEMY_INTERRUPT) { 900, 0, -1, -1 };
    fake_BombState.running = true;
    fake_Bomb.damage = 14;
    EnemySetup_Run(2);
    CHECK_EQ_INT(actor->scaled_life, 6986);
    CHECK_EQ_INT(actor->life, 998);
    CHECK_EQ_INT(actor->life_baseline, 900);
    actor->scaled_life = INT32_MIN + 4;
    actor->life_baseline = 0;
    actor->interrupts[0].life = -1;
    actor->flags |= ENEMY_FLAG_NO_DEATH;
    EnemySetup_Run(1);
    CHECK_EQ_INT(actor->scaled_life, INT32_MAX - 9);
    CHECK_EQ_INT(actor->life, (INT32_MAX - 9) / 7);
    EnemySetup_End();
}

TEST(first_eligible_life_and_time_slots_control_selection_and_countdown)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    actor->interrupts[0] = (ENEMY_INTERRUPT) { 10, 6000, -1, -1 };
    actor->interrupts[1] = (ENEMY_INTERRUPT) {
        90,
        1,
        EnemyEcl_FindSub("other"),
        EnemyEcl_FindSub("other"),
    };
    FrameTimer_Set(&actor->timer, 1);
    EnemySetup_Run(2);
    CHECK_EQ_INT(actor->interrupts[1].life, 90);
    CHECK_EQ_INT(actor->life_to_interrupt, 90);
    CHECK_EQ_INT(g_Gui->boss.seconds, 99);
    CHECK_EQ_INT(g_Gui->boss.hundredths, 98);
    EnemySetup_End();
}

TEST(contacts_use_the_contact_radius_and_graze_every_third_frame)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    actor->flags |= ENEMY_FLAG_GRAZE;
    actor->contact_size.x = 30;
    FrameTimer_Set(&actor->timer, 0);
    fake_Player.contact = 2;
    fake_Player.circle_tests = 0;
    EnemySetup_Run(2);
    CHECK_EQ_INT(fake_Player.circle_tests, 1);
    EnemySetup_CheckFloat(fake_Player.last_radius, 15);
    CHECK_EQ_INT(g_Session->graze, 1);
    CHECK_EQ_INT(g_Session->gauge.value, 500);
    EnemySetup_Run(2);
    CHECK_EQ_INT(g_Session->graze, 1);
    EnemySetup_Run(1);
    CHECK_EQ_INT(g_Session->graze, 2);
    actor->flags |= ENEMY_FLAG_UNSCROLLED;
    EnemySetup_Run(1);
    CHECK_EQ_INT(fake_Player.circle_tests, 4);
    EnemySetup_End();
}

TEST(contact_timer_no_contact_and_intangible_independently_block_collision)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    const int32_t calls = fake_Player.circle_tests;
    FrameTimer_Set(&actor->contact_timer, 2);
    EnemySetup_Run(2);
    CHECK_EQ_INT(fake_Player.circle_tests, calls);
    actor->flags |= ENEMY_FLAG_NO_CONTACT;
    EnemySetup_Run(2);
    CHECK_EQ_INT(fake_Player.circle_tests, calls);
    actor->flags &= ~(uint32_t)ENEMY_FLAG_NO_CONTACT;
    actor->flags |= ENEMY_FLAG_INTANGIBLE;
    EnemySetup_Run(1);
    CHECK_EQ_INT(fake_Player.circle_tests, calls);
    EnemySetup_End();
}

TEST(drops_use_real_items_and_game_rng_with_unrounded_ellipse_products)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    actor->drops.main = ITEM_POINT;
    actor->drops.counts[1] = 1;
    actor->drops.counts[11] = 20;
    actor->drops.spread = (VEC2) { 31.3f, 27.7f };
    RANDOM_STATE state = *g_Random;
    const float angle =
        (float)(RandomState_F32Signed(&state) * (double)MATH_PI);
    VEC3 expected = {};
    float unused = 0;
    X87_SinCosScale(angle, 31.3f, &expected.x, &unused);
    X87_SinCosScale(angle, 27.7f, &unused, &expected.y);
    const float scale = (float)(0.5 + RandomState_F32(&state) * 0.5);
    expected.x = scale * expected.x;
    expected.y = scale * expected.y;
    expected.x = actor->final.pos.x + expected.x;
    expected.y = actor->final.pos.y + expected.y;
    RandomState_F32Signed(&state);
    Enemy_DropItems(actor);
    CHECK_EQ_INT(g_ItemPool->active_count, 0);
    CHECK_EQ_INT(g_ItemPool->items[0].state, ITEM_FALLING);
    CHECK_EQ_INT(g_ItemPool->items[1].state, ITEM_FALLING);
    CHECK_EQ_INT(g_ItemPool->items[2].state, ITEM_FREE);
    const ITEM *const scattered = &g_ItemPool->items[1];
    CHECK_EQ_INT(scattered->type, ITEM_POINT);
    EnemySetup_CheckFloat(scattered->pos.x, expected.x);
    EnemySetup_CheckFloat(scattered->pos.y, expected.y);
    CHECK_EQ_INT(g_Random->generated, state.generated);
    ItemPool_SetEnabled(true);
    Chain_RunCalc();
    CHECK_EQ_INT(g_ItemPool->active_count, 2);
    CHECK_EQ_INT(actor->drops.main, 0);
    for (int32_t i = 0; i < ENEMY_DROP_COUNT; i++) {
        CHECK_EQ_INT(actor->drops.counts[i], 0);
    }
    EnemySetup_End();
}

TEST(a_pending_bomb_divides_the_damage_by_seven)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    actor->invulnerable_timer.current = 0;
    EnemySetup_SpawnBoss();
    fake_BombState.running = true;
    SpellCard_Start(0, 0, "Pending", 120, &g_EnemyPool->bosses[0]->final.pos);
    CHECK(g_SpellCard->bomb_pending);
    fake_Bomb.damage = 14;
    EnemySetup_Run(2);
    CHECK_EQ_INT(actor->life, 98);
    EnemySetup_End();
}

TEST(offscreen_retention_is_separate_for_each_axis_and_uses_sprite_extents)
{
    EnemySetup_Begin();
    ENEMY *const x = EnemySetup_Spawn();
    ENEMY *const y = EnemySetup_Spawn();
    x->flags |= ENEMY_FLAG_RETAIN_X;
    y->flags |= ENEMY_FLAG_RETAIN_Y;
    x->abs.pos.x = -1000;
    y->abs.pos.y = -1000;
    EnemySetup_Run(2);
    CHECK_EQ_INT(g_EnemyPool->count, 2);
    x->flags &= ~(uint32_t)ENEMY_FLAG_RETAIN_X;
    y->flags &= ~(uint32_t)ENEMY_FLAG_RETAIN_Y;
    EnemySetup_Run(1);
    CHECK_EQ_INT(g_EnemyPool->count, 0);
    EnemySetup_End();
}

TEST(missing_subroutine_spawns_an_enemy_that_leaves_on_its_next_update)
{
    EnemySetup_Begin();
    const ENEMY_SPAWN spawn = { .pos = { 0, 100, 0 }, .life = 100 };
    ENEMY *const actor = EnemyPool_Spawn(&spawn, -1);
    CHECK(actor != nullptr);
    CHECK_EQ_INT(g_EnemyPool->count, 1);
    EnemySetup_Run(2);
    CHECK_EQ_INT(g_EnemyPool->count, 0);
    EnemySetup_End();
}

TEST(aim_globals_use_positive_half_pi_when_positions_coincide)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    actor->final.pos = m_Movement->pos;
    actor->abs.pos = m_Movement->pos;
    actor->rel.pos = m_Movement->pos;
    EnemySetup_CheckFloat(actor->host.read_float(actor, -9989), MATH_HALF_PI);
    EnemySetup_CheckFloat(actor->host.read_float(actor, -9956), MATH_HALF_PI);
    EnemySetup_CheckFloat(actor->host.read_float(actor, -9955), MATH_HALF_PI);
    EnemySetup_End();
}

TEST(absolute_paths_ease_linearly_or_add_and_end_on_their_timer)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    EnemySetup_Run(1);
    const VEC3 start = { 1, -2, 4 };
    const VEC3 goal = { 7, 4, 1 };
    Anm_StartInterp(&actor->abs_path, 3, ANM_EASE_LINEAR, &start.x, &goal.x, 3);
    EnemySetup_Run(1);
    EnemySetup_CheckFloat(actor->abs.pos.x, 3);
    EnemySetup_CheckFloat(actor->abs.pos.y, 0);
    EnemySetup_CheckFloat(actor->abs.pos.z, 3);
    EnemySetup_Run(2);
    EnemySetup_CheckFloat(actor->abs.pos.x, 7);
    CHECK_EQ_INT(actor->abs_path.end_time, 0);
    CHECK_EQ_INT(actor->abs_path.timer.current, 3);
    Anm_StartInterp(&actor->abs_path, 2, ANM_EASE_ADD, &start.x, &goal.x, 3);
    EnemySetup_Run(1);
    EnemySetup_CheckFloat(actor->abs.pos.x, start.x + goal.x);
    EnemySetup_Run(1);
    EnemySetup_CheckFloat(actor->abs.pos.x, start.x + goal.x);
    EnemySetup_End();
}

static int32_t M_CountCancelItems(void)
{
    int32_t count = 0;
    for (int32_t i = 0; i < ITEM_CANCEL_COUNT; i++) {
        const ITEM *const item = &g_ItemPool->cancel_items[i];
        count += item->state != ITEM_FREE && item->type == ITEM_CANCEL;
    }
    return count;
}

TEST(bomb_clears_take_life_only_from_cancellable_enemies_in_reach)
{
    EnemySetup_Begin();
    ENEMY *const inside = EnemySetup_Spawn();
    ENEMY *const plain = EnemySetup_Spawn();
    ENEMY *const far = EnemySetup_Spawn();
    inside->flags |= ENEMY_FLAG_CANCELLABLE;
    far->flags |= ENEMY_FLAG_CANCELLABLE;
    inside->life = 100000;
    plain->life = 100000;
    far->life = 100000;
    inside->final.pos = (VEC3) { 36, 100, 0 };
    plain->final.pos = (VEC3) { 0, 100, 0 };
    far->final.pos = (VEC3) { 36.5f, 100, 0 };
    const int32_t items = M_CountCancelItems();
    EnemyPool_ClearCircle((VEC3) { 0, 100, 0 }, 20, true);
    CHECK_EQ_INT(inside->life, 1);
    CHECK_EQ_INT(plain->life, 100000);
    CHECK_EQ_INT(far->life, 100000);
    CHECK_EQ_INT(M_CountCancelItems(), items + 1);
    EnemySetup_End();
}

TEST(bomb_clears_drop_nothing_outside_the_play_area_or_without_items)
{
    EnemySetup_Begin();
    ENEMY *const outside = EnemySetup_Spawn();
    outside->flags |= ENEMY_FLAG_CANCELLABLE;
    outside->life = 10;
    outside->final.pos = (VEC3) { 191, 450, 0 };
    const int32_t items = M_CountCancelItems();
    EnemyPool_ClearCircle(outside->final.pos, 4, true);
    CHECK_EQ_INT(outside->life, 10 - 99999);
    ENEMY *const inside = EnemySetup_Spawn();
    inside->flags |= ENEMY_FLAG_CANCELLABLE;
    inside->final.pos = (VEC3) { 0, 300, 0 };
    EnemyPool_ClearCircle(inside->final.pos, 4, false);
    CHECK_EQ_INT(M_CountCancelItems(), items);
    EnemySetup_End();
}

TEST(scaled_life_takes_the_clear_above_the_baseline)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    actor->flags |= ENEMY_FLAG_CANCELLABLE;
    actor->scaled_damage = true;
    actor->life_baseline = 900;
    actor->scaled_life = 7000000;
    EnemyPool_ClearCircle(actor->final.pos, 0, false);
    CHECK_EQ_INT(actor->scaled_life, 7000000 - 99999);
    CHECK_EQ_INT(actor->life, (7000000 - 99999 - 6300) / 7 + 900);
    EnemySetup_End();
}

TEST(retaliation_clear_fires_back_along_the_heading)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    actor->flags |= ENEMY_FLAG_CANCELLABLE;
    actor->life = 100000;
    actor->final.angle = 0.5f;
    m_Shots->retaliation_shot.angle = 0;
    EnemyPool_ClearCircleWithRetaliation(actor->final.pos, 0, false);
    CHECK_EQ_INT(actor->life, 1);
    const float expected = Angle_Normalize((float)(0.5f + (double)MATH_PI));
    EnemySetup_CheckFloat(m_Shots->retaliation_shot.angle, expected);
    EnemySetup_End();
}

TEST(band_clear_takes_enemies_above_within_the_half_width)
{
    EnemySetup_Begin();
    ENEMY *const edge = EnemySetup_Spawn();
    ENEMY *const level = EnemySetup_Spawn();
    ENEMY *const wide = EnemySetup_Spawn();
    edge->final.pos = (VEC3) { 10, 50, 0 };
    level->final.pos = (VEC3) { 0, 100, 0 };
    wide->final.pos = (VEC3) { -10.5f, 50, 0 };
    ENEMY *const enemies[] = { edge, level, wide };
    for (int32_t i = 0; i < 3; i++) {
        enemies[i]->flags |= ENEMY_FLAG_CANCELLABLE;
        enemies[i]->life = 100000;
    }
    EnemyPool_ClearBand((VEC3) { 0, 100, 0 }, 10, false);
    CHECK_EQ_INT(edge->life, 1);
    CHECK_EQ_INT(level->life, 100000);
    CHECK_EQ_INT(wide->life, 100000);
    EnemySetup_End();
}

TEST(each_bomb_counts_in_g1)
{
    EnemySetup_Begin();
    const int32_t before = g_EnemyPool->int_vars[1];
    EnemyPool_CountBomb();
    EnemyPool_CountBomb();
    CHECK_EQ_INT(g_EnemyPool->int_vars[1], before + 2);
    EnemySetup_End();
}

TEST(a_death_counts_in_g0_and_withholds_the_reward_in_g2)
{
    EnemySetup_Begin();
    int32_t *const vars = EnemySetup_Spawn()->pool->int_vars;
    vars[0] = 3;
    vars[1] = 5;
    vars[2] = 1;
    EnemyPool_CountDeath();
    CHECK_EQ_INT(vars[0], 4);
    CHECK_EQ_INT(vars[1], 5);
    CHECK_EQ_INT(vars[2], 0);
    EnemySetup_End();
}
