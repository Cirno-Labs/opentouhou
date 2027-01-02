#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/fakes/fake.h"
#include "tests/th10/th10_data.h"
#include "tests/th10/th10_ecl_builder.h"
#include "th10/anm.h"
#include "th10/bomb.h"
#include "th10/data.h"
#include "th10/enemy/ecl/file.h"
#include "th10/enemy/ecl/vm.h"
#include "th10/enemy/pool.h"
#include "th10/game_time.h"
#include "th10/gui.h"
#include "th10/session.h"
#include "th10/sound.h"

#include "core/base/memory.h"
#include "core/math/common.h"
#include "stg/chain.h"

#include <math.h>
#include <string.h>

static const TH10_DATA_FILE m_Version = { "th10_0100a.ver", "0100a" };
static uint8_t m_Bytes[4096] = {};
static char *m_Directory = nullptr;

static void M_Register(
    const char *const case_name, const TH10_ECL_SUB *const subs,
    const int32_t count)
{
    m_Directory = TestDir_Prepare(case_name);
    Th10Data_WriteArchive(m_Directory, &m_Version, 1);
    Th10Data_WriteFile(
        m_Directory, "stage01.ecl", m_Bytes,
        Th10Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, subs, count));
    CHECK(Result_Log(Th10Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    memset(&fake_Player, 0, sizeof(fake_Player));
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    fake_PlayerState.state = PLAYER_ALIVE;
    memset(&fake_Item, 0, sizeof(fake_Item));
    Session_Reset();
    Sound_Reset();
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    CHECK(Result_Log(EnemyPool_Register(1), LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    EnemyPool_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th10Data_Unmount();
    Mem_Free(m_Directory);
}

// Spawns an enemy that waits, and runs the update that skips it.
static ENEMY *M_SpawnWaiting(const char *const case_name, const VEC3 pos)
{
    static const TH10_ECL_INSTR main[] = {
        {
            .opcode = ECL_OP_WAIT,
            .arg_count = 1,
            .word_count = 1,
            .words = { { 1000 } },
        },
        { .opcode = ECL_OP_DELETE },
    };
    static const TH10_ECL_SUB subs[] = { { "main", main, 2 } };
    M_Register(case_name, subs, 1);
    const ENEMY_SPAWN spawn = { .pos = pos };
    ENEMY *const enemy = EnemyPool_Spawn(&spawn, EnemyEcl_FindSub("main"));
    Chain_RunCalc();
    return enemy;
}

static TH10_ECL_INSTR M_Spawn(
    const int16_t opcode, const int32_t time, const float x, const float y,
    const int32_t life)
{
    TH10_ECL_INSTR spawn = { .time = time, .opcode = opcode, .arg_count = 6 };
    spawn.word_count = Th10Ecl_PutName(spawn.words, "child");
    spawn.words[spawn.word_count++].f = x;
    spawn.words[spawn.word_count++].f = y;
    spawn.words[spawn.word_count++].i = life;
    spawn.words[spawn.word_count++].i = 0;
    spawn.words[spawn.word_count++].i = -1;
    return spawn;
}

TEST(leaves_the_play_area_only_after_it_was_in_it)
{
    ENEMY *const enemy =
        M_SpawnWaiting("offscreen", (VEC3) { 0.0f, 440.0f, 0.0f });
    enemy->abs.speed = 10.0f;
    enemy->abs.angle = MATH_HALF_PI;
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->count, 0);
    M_Teardown();

    const ENEMY *const outside =
        M_SpawnWaiting("offscreen_unseen", (VEC3) { 0.0f, 500.0f, 0.0f });
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->count, 1);
    CHECK((outside->flags & ENEMY_FLAG_SEEN) == 0);
    M_Teardown();
}

TEST(stays_within_its_bounds)
{
    ENEMY *const enemy =
        M_SpawnWaiting("bounds", (VEC3) { 0.0f, 100.0f, 0.0f });
    enemy->flags |= ENEMY_FLAG_LIMITED;
    enemy->limit_center = (VEC2) { 0.0f, 100.0f };
    enemy->limit_size = (VEC2) { 20.0f, 20.0f };
    enemy->abs.speed = 15.0f;
    Chain_RunCalc();
    CHECK(enemy->final.pos.x == 10.0f && enemy->final.pos.y == 100.0f);
    CHECK(enemy->abs.pos.x == 10.0f);
    M_Teardown();
}

TEST(faces_the_way_it_moves)
{
    ENEMY *const enemy =
        M_SpawnWaiting("facing", (VEC3) { 0.0f, 100.0f, 0.0f });
    enemy->flags |= ENEMY_FLAG_FACES;
    enemy->abs.speed = 2.0f;
    Chain_RunCalc();
    CHECK_EQ_INT(enemy->facing, 1);
    enemy->abs.angle = MATH_PI;
    Chain_RunCalc();
    CHECK_EQ_INT(enemy->facing, -1);
    // Below 0.1 a frame, it turns back to still.
    enemy->abs.speed = 0.05f;
    Chain_RunCalc();
    CHECK_EQ_INT(enemy->facing, 0);
    M_Teardown();
}

TEST(orbits_its_centre)
{
    ENEMY *const enemy = M_SpawnWaiting("orbit", (VEC3) { 0.0f, 100.0f, 0.0f });
    enemy->abs.orbit = true;
    enemy->abs.velocity = (VEC3) { 0.0f, 100.0f, 0.0f };
    enemy->abs.radius = 10.0f;
    enemy->abs.radius_step = 5.0f;
    enemy->abs.angle = 0.0f;
    enemy->abs.speed = MATH_HALF_PI;
    Chain_RunCalc();
    CHECK(enemy->abs.radius == 15.0f);
    CHECK(fabsf(enemy->abs.angle - MATH_HALF_PI) < 1e-6f);
    CHECK(fabsf(enemy->abs.pos.x) <= 0.01f);
    CHECK(enemy->abs.pos.y == 115.0f);
    M_Teardown();
}

TEST(spawns_at_its_position_and_leaves_when_its_script_ends)
{
    const TH10_ECL_INSTR main[] = {
        { .time = 2, .opcode = ECL_OP_DELETE },
    };
    const TH10_ECL_SUB subs[] = { { "main", main, 1 } };
    M_Register("spawn", subs, 1);
    const ENEMY_SPAWN spawn = { .pos = { 10.0f, 20.0f, 0.0f }, .life = 5 };
    const ENEMY *const enemy =
        EnemyPool_Spawn(&spawn, EnemyEcl_FindSub("main"));
    CHECK(enemy->final.pos.x == 10.0f && enemy->final.pos.y == 20.0f);
    CHECK_EQ_INT(enemy->life, 5);
    CHECK_EQ_INT(enemy->timer.current, 1);
    CHECK_EQ_INT(g_EnemyPool->count, 1);
    // The first update skips the enemy, which ran at its spawn; the
    // second runs its frame 1 and the third its delete.
    Chain_RunCalc();
    CHECK_EQ_INT(enemy->timer.current, 1);
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->count, 1);
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->count, 0);
    CHECK(g_EnemyPool->first == nullptr);
    M_Teardown();
}

TEST(a_reset_frees_every_enemy_and_counts_the_spawns_again)
{
    M_SpawnWaiting("reset", (VEC3) {});
    const ENEMY_SPAWN spawn = {};
    EnemyPool_Spawn(&spawn, EnemyEcl_FindSub("main"));
    CHECK_EQ_INT(g_EnemyPool->count, 2);
    CHECK_EQ_INT(g_EnemyPool->spawned, 2);
    EnemyPool_Reset();
    CHECK_EQ_INT(g_EnemyPool->count, 0);
    CHECK_EQ_INT(g_EnemyPool->spawned, 0);
    CHECK(g_EnemyPool->first == nullptr);
    CHECK(g_EnemyPool->last == nullptr);
    EnemyPool_Spawn(&spawn, EnemyEcl_FindSub("main"));
    CHECK_EQ_INT(g_EnemyPool->count, 1);
    CHECK_EQ_INT(g_EnemyPool->spawned, 1);
    M_Teardown();
}

TEST(spawns_from_a_script_and_moves_by_its_velocity)
{
    TH10_ECL_INSTR spawn = {
        .opcode = ECL_OP_SPAWN_ABS,
        .arg_count = 6,
    };
    spawn.word_count = Th10Ecl_PutName(spawn.words, "fairy");
    spawn.words[spawn.word_count++].f = 0.0f;
    spawn.words[spawn.word_count++].f = 100.0f;
    spawn.words[spawn.word_count++].i = 10;
    spawn.words[spawn.word_count++].i = 0;
    spawn.words[spawn.word_count++].i = 0;
    TH10_ECL_INSTR velocity = {
        .opcode = ECL_OP_MOVE_VEL_ABS,
        .arg_count = 2,
        .word_count = 2,
    };
    velocity.words[0].f = 0.0f;
    velocity.words[1].f = 2.0f;
    const TH10_ECL_INSTR wait = {
        .opcode = ECL_OP_WAIT,
        .arg_count = 1,
        .word_count = 1,
        .words = { { 1000 } },
    };
    const TH10_ECL_INSTR end = { .opcode = ECL_OP_DELETE };
    const TH10_ECL_INSTR fairy[] = { velocity, wait, end };
    const TH10_ECL_INSTR main[] = { spawn, wait, end };
    const TH10_ECL_SUB subs[] = { { "fairy", fairy, 3 }, { "main", main, 3 } };
    M_Register("fairy", subs, 2);
    const ENEMY_SPAWN at = { .pos = { 0.0f, 50.0f, 0.0f } };
    EnemyPool_Spawn(&at, EnemyEcl_FindSub("main"));
    // The fairy's first frame ran within the spawner's, before the
    // spawner joined the list.
    CHECK_EQ_INT(g_EnemyPool->count, 2);
    const ENEMY *const enemy = g_EnemyPool->first;
    CHECK_EQ_INT(enemy->life, 10);
    // The velocity comes from the script, after its first frame's move.
    CHECK(enemy->final.pos.x == 0.0f && enemy->final.pos.y == 100.0f);
    Chain_RunCalc();
    Chain_RunCalc();
    CHECK(enemy->final.pos.x == 2.0f);
    Chain_RunCalc();
    CHECK(enemy->final.pos.x == 4.0f);
    M_Teardown();
}

TEST(spawns_from_the_spawner_with_its_variables)
{
    const TH10_ECL_INSTR wait = {
        .opcode = ECL_OP_WAIT,
        .arg_count = 1,
        .word_count = 1,
        .words = { { 1000 } },
    };
    const TH10_ECL_INSTR end = { .opcode = ECL_OP_DELETE };
    const TH10_ECL_INSTR child[] = { wait, end };
    const TH10_ECL_INSTR main[] = {
        M_Spawn(ECL_OP_SPAWN_MIRRORED, 0, 5.0f, 7.0f, 3),
        M_Spawn(ECL_OP_SPAWN_NO_BOSS, 1, 0.0f, 0.0f, 1),
        wait,
        end,
    };
    const TH10_ECL_SUB subs[] = { { "child", child, 2 }, { "main", main, 4 } };
    M_Register("spawn_op", subs, 2);
    const ENEMY_SPAWN at = {
        .pos = { 10.0f, 50.0f, 0.0f },
        .int_vars = { 4 },
        .float_vars = { 0.5f },
    };
    ENEMY *const spawner = EnemyPool_Spawn(&at, EnemyEcl_FindSub("main"));
    CHECK_EQ_INT(g_EnemyPool->count, 2);
    const ENEMY *const enemy = g_EnemyPool->first;
    CHECK(enemy->abs.pos.x == 15.0f && enemy->abs.pos.y == 57.0f);
    CHECK_EQ_INT(enemy->life, 3);
    CHECK_EQ_INT(enemy->drops.main, -1);
    CHECK((enemy->flags & ENEMY_FLAG_MIRRORED) != 0);
    CHECK_EQ_INT(enemy->int_vars[0], 4);
    CHECK(enemy->float_vars[0] == 0.5f);
    // SPAWN_NO_BOSS does nothing while boss 0 is set.
    EnemyPool_AssignBoss(0, spawner);
    Chain_RunCalc();
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->count, 2);
    M_Teardown();
}

// Spawns an enemy at (0, 100) of life and main drop item that waits, with
// no death effect, and runs the update that skips it.
static ENEMY *M_SpawnTarget(
    const char *const case_name, const int32_t life, const int32_t item)
{
    static const TH10_ECL_INSTR main[] = {
        {
            .opcode = ECL_OP_WAIT,
            .arg_count = 1,
            .word_count = 1,
            .words = { { 1000 } },
        },
        { .opcode = ECL_OP_DELETE },
    };
    static const TH10_ECL_SUB subs[] = { { "main", main, 2 } };
    M_Register(case_name, subs, 1);
    const ENEMY_SPAWN spawn = {
        .pos = { 0.0f, 100.0f, 0.0f },
        .life = life,
        .score = 300,
        .item = item,
    };
    ENEMY *const enemy = EnemyPool_Spawn(&spawn, EnemyEcl_FindSub("main"));
    enemy->death_script = -1;
    Chain_RunCalc();
    return enemy;
}

TEST(takes_shot_damage_after_its_invulnerable_frames_and_dies)
{
    ENEMY *const enemy =
        M_SpawnTarget("th10/enemy/pool/damage", 12, ITEM_POWER);
    fake_Player.damage = 5;
    Chain_RunCalc();
    CHECK_EQ_INT(enemy->life, 12);
    CHECK(enemy->flags & ENEMY_FLAG_HIT);
    Chain_RunCalc();
    CHECK_EQ_INT(enemy->life, 7);
    Chain_RunCalc();
    CHECK_EQ_INT(enemy->life, 2);
    CHECK_EQ_INT(fake_Item.spawn_count, 0);
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->count, 0);
    CHECK_EQ_INT(g_Session->score.value, 30);
    CHECK_EQ_INT(fake_Item.spawn_count, 1);
    CHECK_EQ_INT(fake_Item.last_type, ITEM_POWER);
    CHECK_EQ_INT(g_SoundEvents->queue[0], 0x13);
    CHECK(g_SoundEvents->queue[1] == 2 || g_SoundEvents->queue[1] == 3);
    M_Teardown();
}

TEST(takes_a_fifth_of_the_damage_while_the_player_is_dying)
{
    ENEMY *const enemy = M_SpawnTarget("th10/enemy/pool/dying", 100, 0);
    fake_PlayerState.state = PLAYER_DYING;
    fake_Player.damage = 12;
    Chain_RunCalc();
    Chain_RunCalc();
    CHECK_EQ_INT(enemy->life, 98);
    enemy->flags |= ENEMY_FLAG_INVINCIBLE;
    fake_Player.damage = 1000;
    fake_PlayerState.state = PLAYER_ALIVE;
    Chain_RunCalc();
    CHECK(enemy->life < 0);
    CHECK_EQ_INT(g_EnemyPool->count, 1);
    M_Teardown();
}

TEST(touches_the_player_with_its_contact_box)
{
    ENEMY *const enemy = M_SpawnTarget("th10/enemy/pool/contact", 10, 0);
    const int32_t tests = fake_Player.hit_tests;
    Chain_RunCalc();
    CHECK_EQ_INT(fake_Player.hit_tests, tests + 1);
    CHECK(fake_Player.last_hit_size.x == 24.0f);
    enemy->flags |= ENEMY_FLAG_NO_CONTACT;
    Chain_RunCalc();
    CHECK_EQ_INT(fake_Player.hit_tests, tests + 1);
    M_Teardown();
}

TEST(offers_itself_to_the_homing_shots_until_it_leaves)
{
    ENEMY *const enemy = M_SpawnTarget("th10/enemy/pool/target", 10, 0);
    CHECK(fake_PlayerState.homing_target == &enemy->target);
    CHECK(enemy->target.pos.y == 100.0f);
    fake_Player.damage = 100;
    Chain_RunCalc();
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->count, 0);
    CHECK(fake_PlayerState.homing_target == nullptr);
    M_Teardown();
}

TEST(is_lost_to_the_homing_shots_while_it_cannot_be_hit)
{
    ENEMY *const enemy = M_SpawnTarget("th10/enemy/pool/lost", 10, 0);
    CHECK(!enemy->target.lost);
    enemy->flags |= ENEMY_FLAG_NO_HIT;
    Chain_RunCalc();
    CHECK(enemy->target.lost);
    enemy->flags &= ~ENEMY_FLAG_NO_HIT;
    Chain_RunCalc();
    CHECK(!enemy->target.lost);
    M_Teardown();
}

TEST(an_enemy_open_to_shots_slows_the_faith_drain_to_one)
{
    ENEMY *const enemy = M_SpawnTarget("th10/enemy/pool/faith_drain", 10, 0);
    CHECK_EQ_INT(g_Session->faith.decay, 1);
    Session_StartStage();
    enemy->flags |= ENEMY_FLAG_NO_HIT;
    Chain_RunCalc();
    CHECK_EQ_INT(g_Session->faith.decay, 9);
    enemy->flags &= ~(uint32_t)ENEMY_FLAG_NO_HIT;
    Chain_RunCalc();
    CHECK_EQ_INT(g_Session->faith.decay, 1);
    M_Teardown();
}

TEST(drop_opcodes_scatter_the_counted_items_around_it)
{
    TH10_ECL_INSTR add = {
        .opcode = ECL_OP_ADD_EXTRA_DROP,
        .arg_count = 2,
        .word_count = 2,
        .words = { { ITEM_POINT }, { 3 } },
    };
    const TH10_ECL_INSTR main[] = {
        add,
        {
            .opcode = ECL_OP_SET_MAIN_DROP,
            .arg_count = 1,
            .word_count = 1,
            .words = { { ITEM_BIG_POWER } },
        },
        { .opcode = ECL_OP_DROP_ITEMS },
        {
            .opcode = ECL_OP_WAIT,
            .arg_count = 1,
            .word_count = 1,
            .words = { { 1000 } },
        },
        { .opcode = ECL_OP_DELETE },
    };
    const TH10_ECL_SUB subs[] = { { "main", main, 5 } };
    M_Register("th10/enemy/pool/drops", subs, 1);
    const ENEMY_SPAWN spawn = { .pos = { 0.0f, 100.0f, 0.0f } };
    const ENEMY *const enemy =
        EnemyPool_Spawn(&spawn, EnemyEcl_FindSub("main"));
    CHECK_EQ_INT(fake_Item.spawn_count, 4);
    CHECK_EQ_INT(fake_Item.last_type, ITEM_POINT);
    const float dx = fake_Item.last_pos.x;
    const float dy = fake_Item.last_pos.y - 100.0f;
    const float distance = sqrtf(dx * dx + dy * dy);
    CHECK(distance >= 15.99f && distance <= 32.01f);
    CHECK_EQ_INT(enemy->drops.main, 0);
    CHECK_EQ_INT(enemy->drops.counts[ITEM_POINT], 0);
    M_Teardown();
}

TEST(a_boss_drops_the_boss_power_items)
{
    ENEMY *const enemy = M_SpawnTarget("th10/enemy/pool/boss_drop", 10, 0);
    enemy->flags |= ENEMY_FLAG_BOSS;
    ECL_ARG args[] = { { ITEM_POWER } };
    ECL_INSTR instr = {
        .opcode = ECL_OP_SET_MAIN_DROP,
        .arg_count = 1,
        .args = args,
        .word_count = 1,
    };
    EnemyEcl_SetMainDrop(enemy, &enemy->script.root, &instr);
    CHECK_EQ_INT(enemy->drops.main, ITEM_BOSS_POWER);
    M_Teardown();
}

// Builds SET_INTERRUPT of interrupt index at life and time, to sub.
static TH10_ECL_INSTR M_SetInterrupt(
    const int32_t index, const int32_t life, const int32_t time,
    const char *const sub)
{
    TH10_ECL_INSTR instr = { .opcode = ECL_OP_SET_INTERRUPT, .arg_count = 4 };
    instr.words[0].i = index;
    instr.words[1].i = life;
    instr.words[2].i = time;
    instr.word_count = 3 + Th10Ecl_PutName(&instr.words[3], sub);
    return instr;
}

static const TH10_ECL_INSTR m_LongWait[] = {
    {
        .opcode = ECL_OP_WAIT,
        .arg_count = 1,
        .word_count = 1,
        .words = { { 1000 } },
    },
    { .opcode = ECL_OP_DELETE },
};

// Spawns an enemy of life whose main binds interrupt 0 at life 50 and
// time, to sub "next", and runs the update that skips it.
static ENEMY *M_SpawnInterrupted(
    const char *const case_name, const int32_t life, const int32_t time)
{
    static TH10_ECL_INSTR main[3];
    main[0] = M_SetInterrupt(0, 50, time, "next");
    main[1] = m_LongWait[0];
    main[2] = m_LongWait[1];
    const TH10_ECL_SUB subs[] = {
        { "main", main, 3 },
        { "next", m_LongWait, 2 },
    };
    M_Register(case_name, subs, 2);
    const ENEMY_SPAWN spawn = { .pos = { 0.0f, 100.0f, 0.0f }, .life = life };
    ENEMY *const enemy = EnemyPool_Spawn(&spawn, EnemyEcl_FindSub("main"));
    Chain_RunCalc();
    return enemy;
}

static int32_t M_First(const char *const sub)
{
    return EnemyEcl_GetSub(EnemyEcl_FindSub(sub))->first;
}

TEST(an_interrupt_restarts_the_script_once_the_life_falls_to_it)
{
    ENEMY *const enemy =
        M_SpawnInterrupted("th10/enemy/pool/interrupt_life", 100, 0);
    fake_Player.damage = 60;
    Chain_RunCalc();
    CHECK_EQ_INT(enemy->life, 100);
    Chain_RunCalc();
    CHECK_EQ_INT(enemy->life, 50);
    // The new subroutine has run its wait already.
    CHECK_EQ_INT(enemy->script.root.pc, M_First("next") + 1);
    CHECK_EQ_INT(enemy->interrupts[0].life, -1);
    CHECK(!(enemy->flags & ENEMY_FLAG_TIMED_OUT));
    CHECK_EQ_INT(g_EnemyPool->count, 1);
    M_Teardown();
}

TEST(an_interrupt_on_the_timer_shows_the_seconds_and_takes_faith)
{
    ENEMY *const enemy =
        M_SpawnInterrupted("th10/enemy/pool/interrupt_time", 100, 90);
    Session_SetFaith(90000);
    Chain_RunCalc();
    CHECK_EQ_INT(g_Gui->boss.seconds, 2);
    for (int32_t i = 0; i < 88; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(enemy->script.root.pc, M_First("main") + 2);
    CHECK_EQ_INT(g_Gui->boss.seconds, 1);
    Chain_RunCalc();
    CHECK_EQ_INT(enemy->script.root.pc, M_First("next"));
    CHECK_EQ_INT(enemy->life, 50);
    CHECK(enemy->flags & ENEMY_FLAG_TIMED_OUT);
    CHECK_EQ_INT(g_Session->faith.value, 6000);
    CHECK_EQ_INT(g_Gui->boss.seconds, 0);
    M_Teardown();
}

TEST(the_contact_timer_holds_back_the_touch_and_untargeted_the_homing)
{
    static const TH10_ECL_INSTR main[] = {
        {
            .opcode = ECL_OP_SET_CONTACT_TIMER,
            .arg_count = 1,
            .word_count = 1,
            .words = { { 2 } },
        },
        {
            .opcode = ECL_OP_SET_UNTARGETED,
            .arg_count = 1,
            .word_count = 1,
            .words = { { 1 } },
        },
        {
            .opcode = ECL_OP_WAIT,
            .arg_count = 1,
            .word_count = 1,
            .words = { { 1000 } },
        },
        { .opcode = ECL_OP_DELETE },
    };
    static const TH10_ECL_SUB subs[] = { { "main", main, 4 } };
    M_Register("th10/enemy/pool/contact_timer", subs, 1);
    const ENEMY_SPAWN spawn = { .pos = { 0.0f, 100.0f, 0.0f } };
    const ENEMY *const enemy =
        EnemyPool_Spawn(&spawn, EnemyEcl_FindSub("main"));
    CHECK(enemy->flags & ENEMY_FLAG_UNTARGETED);
    CHECK(fake_PlayerState.homing_target == nullptr);
    // The update after the spawn skips it, and the timer runs out over its
    // first two frames.
    for (int32_t i = 0; i < 2; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(fake_Player.hit_tests, 0);
    Chain_RunCalc();
    CHECK_EQ_INT(fake_Player.hit_tests, 1);
    M_Teardown();
}

TEST(a_coverable_enemy_takes_its_covered_script_and_no_hits_while_a_bomb_runs)
{
    static const TH10_ECL_INSTR main[] = {
        {
            .opcode = ECL_OP_SET_COVERED_SCRIPT,
            .arg_count = 2,
            .word_count = 2,
            .words = { { 1 }, { 7 } },
        },
        {
            .opcode = ECL_OP_WAIT,
            .arg_count = 1,
            .word_count = 1,
            .words = { { 1000 } },
        },
        { .opcode = ECL_OP_DELETE },
    };
    static const TH10_ECL_SUB subs[] = { { "main", main, 3 } };
    M_Register("th10/enemy/pool/covered", subs, 1);
    Bomb_Reset();
    const ENEMY_SPAWN spawn = { .pos = { 0.0f, 100.0f, 0.0f } };
    ENEMY *const enemy = EnemyPool_Spawn(&spawn, EnemyEcl_FindSub("main"));
    enemy->facing_script = 3;
    enemy->uncovered_script = 3;
    const uint32_t covered = ENEMY_FLAG_COVERED | ENEMY_FLAG_NO_HIT;
    Chain_RunCalc();
    Chain_RunCalc();
    CHECK((enemy->flags & covered) == 0);
    CHECK(Bomb_Start((VEC3) { 0.0f, 400.0f, 0.0f }).started);
    Chain_RunCalc();
    CHECK((enemy->flags & covered) == covered);
    CHECK_EQ_INT(enemy->facing_script, 7);
    Bomb_Reset();
    Chain_RunCalc();
    CHECK((enemy->flags & covered) == 0);
    CHECK_EQ_INT(enemy->facing_script, 3);
    M_Teardown();
}

TEST(timers_tick_at_a_slowdown_that_starts_in_the_same_update)
{
    static TH10_ECL_INSTR main[3];
    main[0] = (TH10_ECL_INSTR) {
        .opcode = ECL_OP_SET_GAME_SPEED,
        .arg_count = 1,
        .word_count = 1,
    };
    main[0].words[0].f = 0.5f;
    main[1] = m_LongWait[0];
    main[2] = m_LongWait[1];
    const TH10_ECL_SUB subs[] = { { "main", main, 3 } };
    M_Register("th10/enemy/pool/timer_speed", subs, 1);
    GameTime_Resume();
    const ENEMY_SPAWN spawn = { .pos = { 0.0f, 100.0f, 0.0f } };
    ENEMY *const enemy = EnemyPool_Spawn(&spawn, EnemyEcl_FindSub("main"));
    Chain_RunCalc();
    FrameTimer_Set(&enemy->timer, 4);
    FrameTimer_Set(&enemy->invulnerable_timer, 10);
    FrameTimer_Set(&enemy->contact_timer, 10);
    // The script halves the speed in this update, before the timers tick.
    Chain_RunCalc();
    CHECK(GameTime_GetSpeed() == 0.5f);
    CHECK(enemy->timer.elapsed == 4.5f);
    CHECK(enemy->invulnerable_timer.elapsed == 9.5f);
    CHECK(enemy->contact_timer.elapsed == 9.5f);
    GameTime_Resume();
    M_Teardown();
}
