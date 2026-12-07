#include "tests/gfx_recorder.h"
#include "tests/random_reference.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th07/fakes/fake.h"
#include "tests/th07/th07_anm_builder.h"
#include "tests/th07/th07_data.h"
#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/data.h"
#include "th07/enemy.h"
#include "th07/enemy/ecl/file.h"
#include "th07/enemy/ecl/vm.h"
#include "th07/game_time.h"
#include "th07/gui.h"
#include "th07/item_pool.h"
#include "th07/player.h"
#include "th07/playfield.h"
#include "th07/replay.h"
#include "th07/session.h"
#include "th07/sound.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "stg/chain.h"
#include "stg/random.h"
#include "stg/timer.h"

#include <SDL3/SDL.h>
#include <string.h>

#define M_SPRITE 0x900
#define M_SPRITE_SIZE 32.0f
#define M_SEED 77
#define M_CHERRY_OFFSET 1000
// The fake damage test answers with the extra damage for a box this wide.
#define M_EXTRA_SIZE 30.0f
#define M_END { .time = -1 }
#define M_ENTRY(time_, opcode_, arg_)                                          \
    { .time = (time_), .opcode = (opcode_), .arg = (arg_) }
#define M_SPAWN(opcode_, x_, y_, z_, life_, item_, score_)                     \
    {                                                                          \
        .opcode = (opcode_), .arg = 1, .args.spawn = {                         \
            { (x_), (y_), (z_) },                                              \
            (life_),                                                           \
            (item_),                                                           \
            (score_)                                                           \
        }                                                                      \
    }

// The script of an enemy is a per-test callback.
typedef ECL_RUN (*M_RUN)(ENEMY *enemy);

static const TH07_DATA_FILE m_Version = { "th07_0100b.ver", "0100b" };
static char *m_Directory;
static M_RUN m_Run;
static int32_t m_Damage;
static bool m_DamageByBomb;
static int32_t m_ExtraDamage;
static bool m_ExtraByBomb;
// Records flags.mirrored at the first frame of each spawn.
static bool m_MirroredAtStart[FAKE_MAX_CALLS];

static ECL_RUN M_RunEnemy(ENEMY *const enemy)
{
    if (enemy->vm.sprite_data == nullptr) {
        Anm_ResetVm(&enemy->vm);
        Anm_SetSprite(&enemy->vm, M_SPRITE);
        const int32_t index = fake_Ecl.run_count - 1;
        if (index < FAKE_MAX_CALLS) {
            m_MirroredAtStart[index] = enemy->flags.mirrored;
        }
    }
    const ECL_RUN run = m_Run != nullptr ? m_Run(enemy) : ECL_RUN_CONTINUE;
    Timer_Tick(&enemy->script.state.timer);
    return run;
}

static int32_t M_CalcDamage(
    const VEC3 pos, const VEC3 size, bool *const hit_by_bomb)
{
    if (size.x == M_EXTRA_SIZE) {
        *hit_by_bomb = m_ExtraByBomb;
        return m_ExtraDamage;
    }
    *hit_by_bomb = m_DamageByBomb;
    return m_Damage;
}

static void M_WriteAnm(void)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, M_SPRITE_SIZE, M_SPRITE_SIZE);
    AnmBuilder_WriteFile(&builder, m_Directory, "data/stg1enm.anm");
}

static void M_ResetCalls(void)
{
    m_Run = nullptr;
    m_Damage = 0;
    m_DamageByBomb = false;
    m_ExtraDamage = 0;
    m_ExtraByBomb = false;
    memset(&fake_Ascii, 0, sizeof(fake_Ascii));
    memset(&fake_Bullet, 0, sizeof(fake_Bullet));
    memset(&fake_EclFile, 0, sizeof(fake_EclFile));
    memset(&fake_Ecl, 0, sizeof(fake_Ecl));
    memset(&fake_Effect, 0, sizeof(fake_Effect));
    memset(&fake_Gui, 0, sizeof(fake_Gui));
    memset(&fake_Item, 0, sizeof(fake_Item));
    memset(&fake_Player, 0, sizeof(fake_Player));
    memset(&fake_PlayerShots, 0, sizeof(fake_PlayerShots));
    memset(&fake_Replay, 0, sizeof(fake_Replay));
    memset(&fake_Sound, 0, sizeof(fake_Sound));
    fake_Ecl.on_run = M_RunEnemy;
    fake_PlayerShots.on_calc_damage = M_CalcDamage;
    fake_Player.hit = PLAYER_CONTACT_NONE;
    fake_Player.graze = PLAYER_CONTACT_NONE;
    fake_Gui.msg_started = -1;
}

static void M_SetUp(const char *const case_name)
{
    GfxRecorder_Start();
    m_Directory = TestDir_Prepare(case_name);
    Th07Data_WriteArchive(m_Directory, &m_Version, 1);
    Th07Data_WriteMusic(m_Directory, nullptr, 0);
    char *const data = Str_Format("%s/data", m_Directory);
    CHECK(SDL_CreateDirectory(data));
    Mem_Free(data);
    M_WriteAnm();
    CHECK(Result_Log(Th07Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    Random_Seed(M_SEED);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    Playfield_Reset();
    Session_Reset();
    Session_SetStage(1);
    Session_SetShotIndex(1);
    SESSION session = *g_Session;
    session.cherry.offset = M_CHERRY_OFFSET;
    session.cherry.value = M_CHERRY_OFFSET;
    session.cherry.max = M_CHERRY_OFFSET + 200000;
    Session_Restore(&session);
    Session_SetLives(2.0f);
    session = *g_Session;
    session.rank.max = 99;
    Session_Restore(&session);
    Playfield_Update();
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    fake_PlayerState.pos = (VEC3) { 192.0f, 400.0f, 0.0f };
    fake_PlayerState.homing_target = (VEC3) { -999.0f, -999.0f, 0.0f };
    fake_PlayerState.aim_target = (VEC3) { -999.0f, -999.0f, 0.0f };
    memset(&fake_GuiState, 0, sizeof(fake_GuiState));
    memset(&fake_Ascii.state, 0, sizeof(fake_Ascii.state));
    GameTime_Resume();
    M_ResetCalls();
    CHECK(Result_Log(EnemyPool_Register(), LOG_LEVEL_ERROR));
}

static void M_TearDown(void)
{
    EnemyPool_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th07Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static ENEMY *M_SpawnAt(const float x, const float y)
{
    return EnemyPool_Spawn(0, (VEC3) { x, y, 0.0f }, -1, -2, -1, false);
}

static void M_Frame(void)
{
    Chain_RunCalc();
}

static ECL_RUN M_SetLife50(ENEMY *const enemy)
{
    if (enemy->script.state.timer.current == 0) {
        enemy->life = 50;
    }
    return ECL_RUN_CONTINUE;
}

static ECL_RUN M_End(ENEMY *const enemy)
{
    return ECL_RUN_DELETE;
}

TEST(register_loads_the_stage_sprites_and_draws_the_drops)
{
    M_SetUp("register");
    CHECK(Anm_GetSpriteEntry(M_SPRITE) != nullptr);
    RANDOM_STATE rng;
    RandomReference_SetSeed(&rng, M_SEED);
    const uint16_t counter = RandomReference_U16InRange(&rng, 3);
    const uint16_t index = RandomReference_U16InRange(&rng, 8);
    CHECK_EQ_INT(g_EnemyPool->drops.counter, counter);
    CHECK_EQ_INT(g_EnemyPool->drops.index, index);
    CHECK(g_AsciiText->boss_markers[3].pos.x == -999.0f);
    CHECK(g_AsciiText->boss_markers[0].pos.y == -999.0f);
    M_TearDown();
}

TEST(spawn_sets_life_before_the_first_frame_only)
{
    M_SetUp("spawn_life");
    m_Run = M_SetLife50;
    ENEMY *const enemy =
        EnemyPool_Spawn(3, (VEC3) { 10.0f, 20.0f, 0.0f }, 7, 0x105, 900, true);
    CHECK(enemy == &g_EnemyPool->enemies[0]);
    CHECK_EQ_INT(enemy->life, 50);
    CHECK_EQ_INT(enemy->max_life, 50);
    CHECK_EQ_INT(enemy->score, 900);
    CHECK_EQ_INT(enemy->death.item, 5);
    CHECK(enemy->flags.mirrored);
    CHECK_EQ_INT(fake_Ecl.starts[0], 3);
    CHECK(enemy->move.pos.x == 10.0f);
    ENEMY *const other = EnemyPool_Spawn(3, (VEC3) {}, -1, -1, -1, false);
    CHECK(other == &g_EnemyPool->enemies[1]);
    CHECK_EQ_INT(other->score, 100);
    M_TearDown();
}

static ECL_RUN M_CheckVars(ENEMY *const enemy)
{
    CHECK_EQ_INT(enemy->script.state.vars.ints[0], 42);
    return M_SetLife50(enemy);
}

TEST(spawn_with_vars_sets_life_twice_and_the_vars_after_the_start)
{
    M_SetUp("spawn_vars");
    m_Run = M_CheckVars;
    ECL_VARS vars = {};
    vars.ints[0] = 42;
    vars.floats[13] = 2.5f;
    ENEMY *const enemy =
        EnemyPool_SpawnWithVars(4, (VEC3) {}, 7, -1, -1, &vars);
    CHECK_EQ_INT(enemy->life, 7);
    CHECK_EQ_INT(enemy->max_life, 7);
    CHECK(enemy->script.state.vars.floats[13] == 2.5f);
    CHECK(!enemy->flags.mirrored);
    M_TearDown();
}

TEST(spawn_whose_first_frame_ends_the_script_frees_the_slot)
{
    M_SetUp("spawn_end");
    m_Run = M_End;
    ENEMY *const enemy = EnemyPool_Spawn(0, (VEC3) {}, -1, 3, 500, false);
    CHECK(enemy == &g_EnemyPool->enemies[0]);
    CHECK(!enemy->flags.active);
    CHECK_EQ_INT(enemy->score, 100);
    CHECK_EQ_INT(enemy->max_life, 0);
    M_TearDown();
}

TEST(spawn_without_a_free_slot_returns_the_spare)
{
    M_SetUp("spawn_spare");
    for (int32_t i = 0; i < ENEMY_COUNT; i++) {
        CHECK(M_SpawnAt(0.0f, 0.0f) == &g_EnemyPool->enemies[i]);
    }
    fake_Ecl.run_count = 0;
    ENEMY *const enemy = M_SpawnAt(0.0f, 0.0f);
    CHECK(
        enemy < g_EnemyPool->enemies
        || enemy >= g_EnemyPool->enemies + ENEMY_COUNT);
    CHECK_EQ_INT(fake_Ecl.run_count, 0);
    M_TearDown();
}

TEST(timeline_mirrors_ops_2_and_3_before_the_first_frame_and_6_and_7_after)
{
    M_SetUp("timeline_mirror");
    static const ECL_TIMELINE_ENTRY timeline[] = {
        M_SPAWN(ECL_TIMELINE_SPAWN_MIRRORED, 10, 20, 0, -1, -1, -1),
        M_SPAWN(ECL_TIMELINE_SPAWN_MIRRORED_DEFAULT, 10, 20, 0, -1, -1, -1),
        M_SPAWN(ECL_TIMELINE_SPAWN_RANDOM_MIRRORED, 10, 20, 0, -1, -1, -1),
        M_SPAWN(
            ECL_TIMELINE_SPAWN_RANDOM_MIRRORED_DEFAULT, 10, 20, 0, -1, -1, -1),
        M_END,
    };
    fake_EclFile.timelines[0] = timeline;
    fake_EclFile.timeline_count = 1;
    M_Frame();
    CHECK(m_MirroredAtStart[0]);
    CHECK(m_MirroredAtStart[1]);
    CHECK(!m_MirroredAtStart[2]);
    CHECK(!m_MirroredAtStart[3]);
    for (int32_t i = 0; i < 4; i++) {
        CHECK(g_EnemyPool->enemies[i].flags.mirrored);
    }
    M_TearDown();
}

TEST(timeline_random_spawns_draw_each_axis_at_or_below_minus_990)
{
    M_SetUp("timeline_random");
    static const ECL_TIMELINE_ENTRY timeline[] = {
        M_SPAWN(ECL_TIMELINE_SPAWN_RANDOM, -990.0f, 20.0f, -991.0f, 5, -1, -1),
        M_END,
    };
    fake_EclFile.timelines[0] = timeline;
    fake_EclFile.timeline_count = 1;
    RANDOM_STATE rng = *g_Random;
    const float x = RandomReference_F32InRange(&rng, 368.0f);
    const float z = RandomReference_F32InRange(&rng, 800.0f);
    M_Frame();
    const ENEMY *const enemy = &g_EnemyPool->enemies[0];
    CHECK(enemy->move.prev_pos.x == x);
    CHECK(enemy->move.prev_pos.y == 20.0f);
    CHECK(enemy->move.prev_pos.z == z);
    M_TearDown();
}

TEST(timelines_hold_while_the_dialogue_or_a_boss_waits)
{
    M_SetUp("timeline_wait");
    static const ECL_TIMELINE_ENTRY first[] = {
        M_ENTRY(0, ECL_TIMELINE_WAIT_MSG, 0),
        M_ENTRY(1, ECL_TIMELINE_SPAWN_DEFAULT, 1),
        M_END,
    };
    static const ECL_TIMELINE_ENTRY second[] = {
        M_ENTRY(0, ECL_TIMELINE_WAIT_BOSS, 2),
        M_ENTRY(1, ECL_TIMELINE_SPAWN_DEFAULT, 1),
        M_END,
    };
    fake_EclFile.timelines[0] = first;
    fake_EclFile.timelines[1] = second;
    fake_EclFile.timeline_count = 2;
    fake_Gui.msg_holds_timeline = true;
    ENEMY *const boss = M_SpawnAt(100.0f, 100.0f);
    boss->flags.hidden = true;
    fake_Ecl.start_count = 0;
    EnemyPool_AssignBoss(2, boss);
    M_Frame();
    M_Frame();
    CHECK_EQ_INT(g_EnemyPool->timelines[0].time.current, 0);
    CHECK_EQ_INT(g_EnemyPool->timelines[1].time.current, 0);
    fake_Gui.msg_holds_timeline = false;
    M_Frame();
    CHECK_EQ_INT(g_EnemyPool->timelines[0].time.current, 1);
    M_Frame();
    CHECK_EQ_INT(fake_Ecl.start_count, 1);
    EnemyPool_AssignBoss(2, nullptr);
    M_Frame();
    M_Frame();
    CHECK_EQ_INT(fake_Ecl.start_count, 2);
    M_TearDown();
}

TEST(timeline_starts_dialogue_sets_power_and_interrupts_a_boss)
{
    M_SetUp("timeline_ops");
    ECL_TIMELINE_ENTRY timeline[] = {
        M_ENTRY(0, ECL_TIMELINE_START_MSG, 2),
        M_ENTRY(0, ECL_TIMELINE_SET_POWER, 64),
        {
            .opcode = ECL_TIMELINE_INTERRUPT_BOSS,
            .args.interrupt = { .boss = 1, .interrupt = 5 },
        },
        M_ENTRY(0, ECL_TIMELINE_SPAWN_DEFAULT, 1),
        M_END,
    };
    fake_EclFile.timelines[0] = timeline;
    fake_EclFile.timeline_count = 1;
    Session_SetCharacter(2);
    static ENEMY boss;
    EnemyPool_AssignBoss(1, &boss);
    fake_GuiState.boss.present = true;
    RANDOM_STATE rng = *g_Random;
    Session_DrawChecksumKeys();
    const uint16_t seed = g_Random->seed;
    Random_RestoreSeed(rng.seed);
    M_Frame();
    CHECK_EQ_INT(fake_Gui.msg_started, 22);
    CHECK(g_Session->player.power == 64.0f);
    CHECK_EQ_INT(g_Random->seed, seed);
    CHECK_EQ_INT(boss.script.pending_interrupt, 5);
    CHECK_EQ_INT(fake_Ecl.start_count, 0);
    M_TearDown();
}

static ECL_RUN M_SetVelocity(ENEMY *const enemy)
{
    enemy->move.velocity = (VEC3) { 2.0f, 1.0f, 4.0f };
    return ECL_RUN_CONTINUE;
}

TEST(enemies_move_at_the_game_speed_and_keep_the_last_step)
{
    M_SetUp("move");
    m_Run = M_SetVelocity;
    ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f);
    ENEMY *const mirrored =
        EnemyPool_Spawn(0, (VEC3) { 100.0f, 100.0f, 0.0f }, -1, -2, -1, true);
    GameTime_SlowDown(0.5f);
    M_Frame();
    M_Frame();
    CHECK(enemy->move.pos.x == 102.0f);
    CHECK(enemy->move.pos.y == 101.0f);
    CHECK(enemy->move.prev_pos.x == 101.0f);
    CHECK(enemy->move.step.x == 1.0f);
    CHECK(mirrored->move.pos.x == 98.0f);
    M_TearDown();
}

TEST(leaving_the_play_area_despawns_a_boss_and_marks_the_replay)
{
    M_SetUp("leave");
    ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f);
    enemy->flags.boss = true;
    enemy->boss_index = 1;
    enemy->flags.death = ENEMY_DEATH_KEEP;
    EnemyPool_AssignBoss(1, enemy);
    fake_GuiState.boss.present = true;
    M_Frame();
    CHECK(enemy->flags.on_screen);
    enemy->move.pos.x = 400.0f + M_SPRITE_SIZE;
    M_Frame();
    CHECK(!enemy->flags.active);
    CHECK(g_EnemyPool->bosses[1] == nullptr);
    CHECK(!g_Gui->boss.present);
    CHECK((fake_Replay.events & REPLAY_EVENT_ENEMY_GONE) != 0);
    M_TearDown();
}

TEST(a_trail_keeps_the_enemy_until_its_end_leaves_too)
{
    M_SetUp("trail_leave");
    ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f);
    enemy->trail.flags = ENEMY_TRAIL_ON;
    enemy->trail.count = 3;
    enemy->trail.step = 1;
    for (int32_t i = 0; i < 3; i++) {
        M_Frame();
    }
    enemy->move.pos.x = 500.0f;
    M_Frame();
    M_Frame();
    CHECK(enemy->flags.active);
    CHECK(enemy->trail.boxes[2].pos.x == 100.0f);
    M_Frame();
    CHECK(!enemy->flags.active);
    M_TearDown();
}

TEST(a_life_callback_restarts_the_script_and_kills_the_other_enemies)
{
    M_SetUp("life_callback");
    ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f);
    ENEMY *const other = M_SpawnAt(150.0f, 100.0f);
    other->flags.shootable = false;
    other->script.death_sub = 9;
    // The callback kills every enemy but the bosses, and this one too
    // otherwise.
    enemy->flags.boss = true;
    enemy->life = 100;
    enemy->callbacks.life[2] = 120;
    enemy->callbacks.life_sub[2] = 6;
    enemy->callbacks.time = 500;
    enemy->script.periodic.sub = 3;
    enemy->script.depth = 4;
    enemy->shots.interval = 9;
    fake_Ecl.start_count = 0;
    const int32_t runs = fake_Ecl.run_count;
    M_Frame();
    CHECK_EQ_INT(enemy->life, 120);
    CHECK_EQ_INT(enemy->callbacks.life[2], -1);
    CHECK_EQ_INT(enemy->callbacks.time, -1);
    CHECK_EQ_INT(enemy->script.periodic.sub, -1);
    CHECK_EQ_INT(enemy->script.depth, 0);
    CHECK_EQ_INT(enemy->shots.interval, 0);
    CHECK(enemy->shots.rank_speed_high == 0.5f);
    CHECK_EQ_INT(fake_Ecl.starts[0], 6);
    CHECK_EQ_INT(fake_Ecl.starts[1], 9);
    CHECK_EQ_INT(other->life, 0);
    // The script runs again in the frame of the callback.
    CHECK_EQ_INT(fake_Ecl.run_count - runs, 3);
    M_TearDown();
}

TEST(the_timer_callback_takes_a_quarter_of_the_cherry_less_its_last_digit)
{
    M_SetUp("timer_callback");
    ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f);
    enemy->flags.boss = true;
    enemy->life = 1000;
    enemy->callbacks.time = 120;
    enemy->callbacks.time_sub = 4;
    enemy->callbacks.life[0] = 300;
    enemy->callbacks.life[1] = 200;
    enemy->script.death_sub = 8;
    Timer_Set(&enemy->callbacks.timer, 0);
    EnemyPool_StartSpellCard(0, 5000, 1);
    SESSION session = *g_Session;
    session.cherry.value = M_CHERRY_OFFSET + 12345;
    Session_Restore(&session);
    M_Frame();
    CHECK_EQ_INT(g_Gui->boss.seconds, 2);
    enemy->callbacks.timer.current = 120;
    fake_Ecl.start_count = 0;
    M_Frame();
    CHECK_EQ_INT(fake_Ecl.starts[0], 4);
    CHECK_EQ_INT(enemy->life, 300);
    CHECK_EQ_INT(enemy->callbacks.life[0], -1);
    CHECK_EQ_INT(enemy->callbacks.life[1], 200);
    CHECK_EQ_INT(enemy->callbacks.time_sub, 8);
    CHECK_EQ_INT(g_EnemyPool->spell_card.state, ENEMY_SPELL_TIMED_OUT);
    CHECK(!g_EnemyPool->spell_card.capturable);
    CHECK_EQ_INT(g_EnemyPool->spell_card.bonus, 0);
    CHECK_EQ_INT(fake_Bullet.clear_and_kept_lasers_count, 1);
    CHECK_EQ_INT(g_Session->cherry.value, M_CHERRY_OFFSET + 12345 - 3080);
    M_TearDown();
}

TEST(halted_enemies_hold_their_timer_and_flash_by_the_hit_before_them)
{
    M_SetUp("halted");
    ENEMY *const hit = M_SpawnAt(100.0f, 100.0f);
    ENEMY *const halted = M_SpawnAt(150.0f, 100.0f);
    halted->flags.halted_by_bomb = true;
    M_Frame();
    const int32_t timer = halted->callbacks.timer.current;
    hit->life = 1000;
    fake_PlayerState.state.value = PLAYER_DYING;
    m_Damage = 5;
    const int32_t runs = fake_Ecl.run_count;
    M_Frame();
    CHECK_EQ_INT(fake_Ecl.run_count - runs, 1);
    CHECK_EQ_INT(halted->callbacks.timer.current, timer);
    CHECK(hit->vm.use_color2);
    CHECK(halted->vm.use_color2);
    CHECK_EQ_INT(hit->vm.color2 & 0xffffffu, 0xff80c0u);
    M_TearDown();
}

TEST(enemies_go_to_the_draw_list_they_name_last_first)
{
    M_SetUp("draw_lists");
    ENEMY *const low = M_SpawnAt(100.0f, 100.0f);
    ENEMY *const high = M_SpawnAt(150.0f, 100.0f);
    ENEMY *const low2 = M_SpawnAt(200.0f, 100.0f);
    ENEMY *const hidden = M_SpawnAt(200.0f, 100.0f);
    high->draw_list = ENEMY_DRAW_HIGH;
    hidden->flags.hidden = true;
    M_Frame();
    CHECK(g_EnemyPool->draw_lists[ENEMY_DRAW_LOW] == low2);
    CHECK(low2->next_drawn == low);
    CHECK(low->next_drawn == nullptr);
    CHECK(g_EnemyPool->draw_lists[ENEMY_DRAW_HIGH] == high);
    CHECK(g_EnemyPool->draw_lists[1] == nullptr);
    M_TearDown();
}

TEST(removed_enemies_score_and_drop_their_item)
{
    M_SetUp("death_remove");
    ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f);
    enemy->score = 5000;
    enemy->death.item = ITEM_BOMB;
    enemy->death.effect = 1;
    enemy->death.particle_color = 2;
    m_Damage = 1;
    m_DamageByBomb = true;
    M_Frame();
    CHECK(!enemy->flags.active);
    CHECK_EQ_INT(g_Session->score.value, 500);
    CHECK_EQ_INT(fake_Item.spawn_count, 1);
    CHECK_EQ_INT(fake_Item.spawns[0].type, ITEM_BOMB);
    CHECK_EQ_INT(fake_Item.spawns[0].state, ITEM_HOMING);
    CHECK_EQ_INT(fake_Effect.spawn_count, 3);
    CHECK_EQ_INT(fake_Effect.spawns[0].type, EFFECT_PARTICLE + 2);
    CHECK_EQ_INT(fake_Effect.spawns[1].type, 1);
    CHECK_EQ_INT(fake_Effect.spawns[2].count, 4);
    CHECK_EQ_INT(fake_Sound.sounds[0], SOUND_EFFECT_ENEMY_DEATH_0);
    M_TearDown();
}

TEST(surviving_enemies_spawn_their_effect_four_times_and_still_sound)
{
    M_SetUp("death_survive");
    ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f);
    ENEMY *const second = M_SpawnAt(100.0f, 100.0f);
    second->flags.death = ENEMY_DEATH_SURVIVE;
    second->death.effect = 2;
    fake_GuiState.boss.present = true;
    enemy->life = 100;
    m_Damage = 1;
    M_Frame();
    CHECK(second->flags.active);
    CHECK_EQ_INT(second->life, 1);
    CHECK(!second->flags.takes_damage);
    CHECK_EQ_INT(second->flags.death, ENEMY_DEATH_REMOVE);
    CHECK(!g_Gui->boss.present);
    CHECK_EQ_INT(fake_Effect.spawn_count, 5);
    CHECK_EQ_INT(fake_Effect.spawns[3].type, 2);
    CHECK_EQ_INT(fake_Effect.spawns[4].type, EFFECT_PARTICLE);
    CHECK_EQ_INT(fake_Sound.sounds[1], SOUND_EFFECT_ENEMY_DEATH_1);
    CHECK((fake_Replay.events & REPLAY_EVENT_ENEMY_GONE) != 0);
    M_TearDown();
}

static bool M_NextKillDropsItem7(void)
{
    return g_EnemyPool->drops.counter % 3 == 0 && g_EnemyPool->drops.index == 7;
}

TEST(the_drop_table_drops_for_every_third_enemy)
{
    M_SetUp("drop_table");
    for (int32_t i = 0; i < 200 && !M_NextKillDropsItem7(); i++) {
        ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f);
        enemy->death.item = -1;
        enemy->death.effect = -1;
        m_Damage = 1;
        M_Frame();
    }
    CHECK_EQ_INT(g_EnemyPool->drops.index, 7);
    const int32_t counter = g_EnemyPool->drops.counter;
    CHECK_EQ_INT(counter % 3, 0);
    m_Damage = 0;
    memset(&fake_Effect, 0, sizeof(fake_Effect));
    memset(&fake_Item, 0, sizeof(fake_Item));
    for (int32_t i = 0; i < 4; i++) {
        ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f);
        enemy->death.item = -1;
        enemy->death.effect = -1;
    }
    m_Damage = 1;
    M_Frame();
    CHECK_EQ_INT(fake_Item.spawn_count, 2);
    CHECK_EQ_INT(fake_Item.spawns[0].type, ITEM_CHERRY);
    CHECK_EQ_INT(fake_Item.spawns[1].type, ITEM_POINT);
    CHECK_EQ_INT(fake_Item.spawns[0].state, ITEM_FALLING);
    CHECK_EQ_INT(g_EnemyPool->drops.counter, counter + 4);
    CHECK_EQ_INT(g_EnemyPool->drops.index, 9);
    CHECK_EQ_INT(fake_Effect.spawns[0].count, 6);
    M_TearDown();
}

TEST(bonus_clears_start_at_2000_even_above_the_maximum)
{
    M_SetUp("clear_bonus");
    ENEMY *const boss = M_SpawnAt(100.0f, 100.0f);
    boss->flags.boss = true;
    ENEMY *const grazeable = M_SpawnAt(50.0f, 60.0f);
    grazeable->flags.grazeable = true;
    grazeable->trail.flags = ENEMY_TRAIL_ON;
    grazeable->trail.count = 12;
    ENEMY *const plain = M_SpawnAt(50.0f, 60.0f);
    plain->flags.shootable = false;
    plain->script.death_sub = 12;
    fake_Ecl.start_count = 0;
    CHECK_EQ_INT(EnemyPool_ClearForBonus(0, 5), 5 + 2000);
    CHECK_EQ_INT(fake_Ascii.popup_count, 3);
    CHECK_EQ_INT(fake_Ascii.popups[0].value, 2000);
    CHECK_EQ_INT(
        fake_Ascii.popups[0].color, COLOR_ARGB(0xff, 0xff, 0xff, 0x00));
    CHECK_EQ_INT(fake_Ascii.popups[1].value, 0);
    CHECK_EQ_INT(fake_Item.spawn_count, 3);
    CHECK_EQ_INT(fake_Item.spawns[2].type, ITEM_STAR);
    CHECK_EQ_INT(fake_Item.spawns[2].state, ITEM_HOMING);
    CHECK_EQ_INT(boss->life, 1);
    CHECK_EQ_INT(grazeable->life, 0);
    CHECK_EQ_INT(fake_Ecl.starts[0], 12);
    CHECK_EQ_INT(EnemyPool_ClearForBonus(2050, 0), 2000 + 2030 + 2050);
    CHECK_EQ_INT(fake_Ascii.popups[4].color, COLOR_WHITE);
    CHECK_EQ_INT(
        fake_Ascii.popups[5].color, COLOR_ARGB(0xff, 0xff, 0xff, 0x00));
    M_TearDown();
}

TEST(a_boss_slot_marks_a_boss_in_the_session)
{
    M_SetUp("boss_active");
    CHECK(!g_Session->fight.boss);
    static ENEMY boss;
    EnemyPool_AssignBoss(7, &boss);
    CHECK(g_Session->fight.boss);
    EnemyPool_AssignBoss(7, nullptr);
    CHECK(!g_Session->fight.boss);
    M_TearDown();
}

// Updates and draws a frame. Returns the quads drawn.
static int32_t M_DrawFrame(void)
{
    M_Frame();
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    return GfxRecorder_QuadCount();
}

TEST(trails_draw_a_copy_on_every_step_th_box)
{
    M_SetUp("trail_copies");
    ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f);
    enemy->trail.flags = ENEMY_TRAIL_ON | ENEMY_TRAIL_FADE;
    enemy->trail.count = 5;
    enemy->trail.step = 2;
    M_DrawFrame();
    M_DrawFrame();
    // The head and the boxes at 2 and 4, while those are on the trail.
    CHECK_EQ_INT(M_DrawFrame(), 2);
    M_DrawFrame();
    CHECK_EQ_INT(M_DrawFrame(), 3);
    const GFX_RECORDED_QUAD *const last = GfxRecorder_Quad(2);
    CHECK_EQ_INT(last->vertices[0].color.alpha, 0xff - 0xff * 4 / 5);
    CHECK_EQ_INT(enemy->vm.color >> 24, 0xff);
    enemy->trail.flags |= ENEMY_TRAIL_HIDE_HEAD;
    CHECK_EQ_INT(M_DrawFrame(), 2);
    M_TearDown();
}

TEST(a_strip_runs_through_the_boxes_up_to_the_first_gone_one)
{
    M_SetUp("trail_strip");
    ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f);
    enemy->trail.flags = ENEMY_TRAIL_ON | ENEMY_TRAIL_STRIP;
    enemy->trail.count = 4;
    enemy->trail.step = 1;
    for (int32_t i = 0; i < 3; i++) {
        M_DrawFrame();
    }
    // The head and three quads through the four boxes.
    CHECK_EQ_INT(M_DrawFrame(), 4);
    const GFX_RECORDED_QUAD *const first = GfxRecorder_Quad(1);
    CHECK(first->vertices[0].position.y == 100.0f + 16.0f + 16.0f + 0.5f);
    CHECK(first->vertices[1].position.y == 100.0f + 16.0f - 16.0f + 0.5f);
    CHECK(GfxRecorder_Quad(3)->vertices[2].position.x == 100.0f + 32.0f + 0.5f);
    enemy->trail.boxes[1].pos.x = -999.0f;
    // The update shifts the gone box to 2; the strip stops there.
    CHECK_EQ_INT(M_DrawFrame(), 2);
    M_TearDown();
}

// Spawns an enemy at 100, 100 with life to spare.
static ENEMY *M_SpawnTarget(void)
{
    ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f);
    enemy->life = 100000;
    return enemy;
}

// Runs a frame in which the shots deal damage, with the callback timer of
// enemy at frame. Returns the life it took.
static int32_t M_HurtAt(ENEMY *const enemy, const int32_t damage, int32_t frame)
{
    Timer_Set(&enemy->callbacks.timer, frame);
    m_Damage = damage;
    const int32_t life = enemy->life;
    M_Frame();
    return life - enemy->life;
}

static int32_t M_Hurt(ENEMY *const enemy, const int32_t damage)
{
    return M_HurtAt(enemy, damage, 0);
}

// Runs M_HurtAt and returns the cherry it gained.
static int32_t M_CherryAt(
    ENEMY *const enemy, const int32_t damage, const int32_t frame)
{
    const int32_t cherry = g_Session->cherry.value;
    M_HurtAt(enemy, damage, frame);
    return g_Session->cherry.value - cherry;
}

TEST(shots_score_cherry_by_the_stage_and_more_on_unfocused_bosses)
{
    M_SetUp("damage_cherry");
    ENEMY *const enemy = M_SpawnTarget();
    // Stage 1: 60 / (30 - 2) and 60 / (10 - 0) tens.
    CHECK_EQ_INT(M_CherryAt(enemy, 60, 0), 20);
    enemy->flags.boss = true;
    CHECK_EQ_INT(M_CherryAt(enemy, 60, 0), 60);
    // Stage 3: 49 / (10 - 2).
    Session_SetStage(3);
    CHECK_EQ_INT(M_CherryAt(enemy, 49, 0), 60);
    // Stage 5: 60 / (10 - 3) tens up to 70, and 60 / (30 - 10).
    Session_SetStage(5);
    CHECK_EQ_INT(M_CherryAt(enemy, 60, 0), 70);
    fake_PlayerState.move.focused = true;
    CHECK_EQ_INT(M_CherryAt(enemy, 60, 0), 30);
    // Damage too small for points scores 10 on odd frames while focused.
    CHECK_EQ_INT(M_CherryAt(enemy, 5, 0), 0);
    CHECK_EQ_INT(M_CherryAt(enemy, 5, 1), 10);
    enemy->flags.boss = false;
    CHECK_EQ_INT(M_CherryAt(enemy, 60, 0), 0);
    fake_PlayerState.move.focused = false;
    CHECK_EQ_INT(M_CherryAt(enemy, 60, 0), 30);
    CHECK_EQ_INT(M_CherryAt(enemy, 5, 0), 10);
    // The stage counts up to 5.
    Session_SetStage(6);
    CHECK_EQ_INT(M_CherryAt(enemy, 57, 0), 20);
    fake_Player.bombing = true;
    CHECK_EQ_INT(M_CherryAt(enemy, 60, 0), 0);
    M_TearDown();
}

TEST(shots_deal_at_most_70_and_score_a_fifth_of_it)
{
    M_SetUp("damage_cap");
    ENEMY *const enemy = M_SpawnTarget();
    const uint32_t score = g_Session->score.value;
    CHECK_EQ_INT(M_Hurt(enemy, 100), 70);
    // GameManager_AddScore takes tens.
    CHECK_EQ_INT(g_Session->score.value - score, 14);
    CHECK_EQ_INT(enemy->last_damage, 70);
    // Damage still scores where it takes no life.
    enemy->flags.takes_damage = false;
    CHECK_EQ_INT(M_Hurt(enemy, 34), 0);
    CHECK_EQ_INT(g_Session->score.value - score, 14 + 6);
    CHECK_EQ_INT(enemy->last_damage, 0);
    M_TearDown();
}

TEST(shot_0_cuts_the_damage_to_enemies_but_bosses_on_stages_4_to_6)
{
    M_SetUp("damage_shot_0");
    Session_SetShotIndex(0);
    ENEMY *const enemy = M_SpawnTarget();
    Session_SetStage(3);
    CHECK_EQ_INT(M_Hurt(enemy, 64), 64);
    Session_SetStage(4);
    CHECK_EQ_INT(M_Hurt(enemy, 64), 64 - 16 - 4);
    Session_SetStage(5);
    CHECK_EQ_INT(M_Hurt(enemy, 64), 32);
    Session_SetStage(6);
    CHECK_EQ_INT(M_Hurt(enemy, 64), 32);
    Session_SetStage(7);
    CHECK_EQ_INT(M_Hurt(enemy, 64), 64);
    Session_SetStage(5);
    // The cut goes with the cherry, which focus and the bomb stop.
    fake_PlayerState.move.focused = true;
    CHECK_EQ_INT(M_Hurt(enemy, 64), 64);
    fake_PlayerState.move.focused = false;
    fake_Player.bombing = true;
    CHECK_EQ_INT(M_Hurt(enemy, 64), 64);
    fake_Player.bombing = false;
    enemy->flags.boss = true;
    CHECK_EQ_INT(M_Hurt(enemy, 64), 64);
    Session_SetShotIndex(1);
    enemy->flags.boss = false;
    CHECK_EQ_INT(M_Hurt(enemy, 64), 64);
    M_TearDown();
}

TEST(shot_0_takes_20_and_30_cherry_down_by_10_on_odd_frames)
{
    M_SetUp("damage_shot_0_odd");
    Session_SetShotIndex(0);
    ENEMY *const enemy = M_SpawnTarget();
    CHECK_EQ_INT(M_CherryAt(enemy, 60, 0), 20);
    CHECK_EQ_INT(M_CherryAt(enemy, 60, 1), 10);
    CHECK_EQ_INT(M_CherryAt(enemy, 90, 3), 20);
    CHECK_EQ_INT(M_CherryAt(enemy, 120, 1), 40);
    CHECK_EQ_INT(M_CherryAt(enemy, 5, 1), 10);
    Session_SetShotIndex(1);
    CHECK_EQ_INT(M_CherryAt(enemy, 60, 1), 20);
    M_TearDown();
}

TEST(spell_cards_cut_shots_to_a_seventh_and_bombs_once_bombed)
{
    M_SetUp("damage_spell");
    ENEMY *const enemy = M_SpawnTarget();
    EnemyPool_StartSpellCard(0, 0, 1);
    CHECK_EQ_INT(M_Hurt(enemy, 50), 7);
    CHECK_EQ_INT(M_Hurt(enemy, 5), 1);
    m_DamageByBomb = true;
    CHECK_EQ_INT(M_Hurt(enemy, 50), 0);
    EnemyPool_BombSpellCard();
    CHECK_EQ_INT(M_Hurt(enemy, 50), 20);
    CHECK_EQ_INT(M_Hurt(enemy, 7), 2);
    CHECK_EQ_INT(M_Hurt(enemy, 2), 1);
    CHECK_EQ_INT(enemy->last_damage, 1);
    EnemyPool_EndSpellCard();
    CHECK_EQ_INT(M_Hurt(enemy, 50), 50);
    M_TearDown();
}

TEST(invulnerable_bosses_take_a_ninth_and_others_nothing)
{
    M_SetUp("damage_invulnerable");
    ENEMY *const enemy = M_SpawnTarget();
    ENEMY *const boss = M_SpawnAt(150.0f, 100.0f);
    boss->flags.boss = true;
    boss->life = 100000;
    Timer_Set(&enemy->invulnerable_timer, 2);
    Timer_Set(&boss->invulnerable_timer, 2);
    int32_t life = boss->life;
    CHECK_EQ_INT(M_Hurt(enemy, 64), 0);
    CHECK_EQ_INT(life - boss->life, 7);
    CHECK_EQ_INT(boss->last_damage, 7);
    CHECK_EQ_INT(enemy->invulnerable_timer.current, 1);
    // A spell card cuts first.
    EnemyPool_StartSpellCard(0, 0, 1);
    life = boss->life;
    CHECK_EQ_INT(M_Hurt(enemy, 63), 0);
    CHECK_EQ_INT(life - boss->life, 1);
    EnemyPool_EndSpellCard();
    CHECK_EQ_INT(M_Hurt(enemy, 45), 45);
    CHECK_EQ_INT(enemy->invulnerable_timer.current, 0);
    M_TearDown();
}

TEST(the_extra_hitbox_adds_its_damage_over_2_5_and_sets_the_bomb_hit)
{
    M_SetUp("damage_extra");
    ENEMY *const enemy = M_SpawnTarget();
    m_ExtraDamage = 9;
    CHECK_EQ_INT(M_Hurt(enemy, 10), 10);
    CHECK_EQ_INT(fake_PlayerShots.damage_count, 1);
    enemy->extra_hitbox_size = (VEC3) { M_EXTRA_SIZE, 10.0f, 10.0f };
    CHECK_EQ_INT(M_Hurt(enemy, 10), 13);
    CHECK_EQ_INT(fake_PlayerShots.damage_count, 3);
    CHECK_EQ_INT(M_Hurt(enemy, 0), 3);
    // A bomb in the extra hitbox adds nothing.
    m_ExtraByBomb = true;
    CHECK_EQ_INT(M_Hurt(enemy, 10), 10);
    // The bomb hit is that of the extra hitbox, whatever the first says.
    EnemyPool_StartSpellCard(0, 0, 1);
    CHECK_EQ_INT(M_Hurt(enemy, 49), 0);
    m_ExtraByBomb = false;
    m_DamageByBomb = true;
    CHECK_EQ_INT(M_Hurt(enemy, 46), (46 + 3) / 7);
    M_TearDown();
}

TEST(contact_tests_every_sixth_trail_box_narrowing_with_the_trail)
{
    M_SetUp("contact_trail");
    ENEMY *const enemy = M_SpawnTarget();
    enemy->trail.flags = ENEMY_TRAIL_ON | ENEMY_TRAIL_NARROW;
    enemy->trail.count = 20;
    enemy->trail.contact_count = 14;
    enemy->trail.step = 1;
    fake_Player.hit = PLAYER_CONTACT_BOX;
    const int32_t life = enemy->life;
    M_Frame();
    // The head and boxes 1, 7 and 13 each cost 10 life.
    CHECK_EQ_INT(fake_Player.hit_count, 4);
    CHECK_EQ_INT(life - enemy->life, 40);
    CHECK_EQ_INT(fake_Player.graze_count, 0);
    CHECK(fake_Player.hits[0].size.x == 12.0f / 1.5f);
    CHECK(fake_Player.hits[2].pos.x == -999.0f);
    const float narrow = 12.0f - 12.0f * 7.0f * (1.0f / 14.0f);
    CHECK(fake_Player.hits[2].size.y == narrow / 1.5f);
    enemy->trail.flags = ENEMY_TRAIL_ON;
    fake_Player.hit_count = 0;
    M_Frame();
    CHECK(fake_Player.hits[3].size.z == 12.0f / 1.5f);
    int32_t before = enemy->life;
    enemy->flags.boss = true;
    M_Frame();
    CHECK_EQ_INT(enemy->life, before);
    enemy->flags.contact_damage = false;
    fake_Player.hit_count = 0;
    M_Frame();
    CHECK_EQ_INT(fake_Player.hit_count, 0);
    M_TearDown();
}

TEST(grazeable_enemies_graze_every_sixth_frame_and_cost_no_life)
{
    M_SetUp("contact_graze");
    ENEMY *const enemy = M_SpawnTarget();
    enemy->flags.grazeable = true;
    enemy->trail.flags = ENEMY_TRAIL_ON;
    enemy->trail.count = 8;
    enemy->trail.contact_count = 8;
    enemy->trail.step = 1;
    fake_Player.hit = PLAYER_CONTACT_BOX;
    const int32_t life = enemy->life;
    // The timer is at 0 and has ticked: the head and boxes 1 and 7.
    M_Frame();
    CHECK_EQ_INT(fake_Player.graze_count, 3);
    CHECK(fake_Player.grazes[0].size.x == 12.0f / 0.7f);
    for (int32_t i = 1; i < 6; i++) {
        M_Frame();
    }
    CHECK_EQ_INT(fake_Player.graze_count, 3);
    M_Frame();
    CHECK_EQ_INT(fake_Player.graze_count, 6);
    CHECK_EQ_INT(enemy->life, life);
    // A held timer has not ticked.
    enemy->callbacks.timer.previous = enemy->callbacks.timer.current = 12;
    M_Frame();
    CHECK_EQ_INT(fake_Player.graze_count, 6);
    M_TearDown();
}

TEST(targets_go_to_the_lowest_enemy_unless_a_boss_is_nearer_in_x)
{
    M_SetUp("targets");
    M_SpawnAt(50.0f, 100.0f);
    M_SpawnAt(300.0f, 200.0f);
    M_SpawnAt(250.0f, 150.0f);
    M_Frame();
    CHECK(g_Player->homing_target.x == 300.0f);
    CHECK(g_Player->aim_target.x == -999.0f);
    CHECK(!g_Player->target_found);
    ENEMY *const far = M_SpawnAt(260.0f, 50.0f);
    ENEMY *const near = M_SpawnAt(180.0f, 60.0f);
    far->flags.boss = true;
    near->flags.boss = true;
    fake_PlayerState.homing_target = (VEC3) { -999.0f, -999.0f, 0.0f };
    M_Frame();
    CHECK(g_Player->homing_target.x == 180.0f);
    CHECK(g_Player->target_found);
    // Once found, later enemies keep it.
    M_SpawnAt(190.0f, 300.0f);
    M_Frame();
    CHECK(g_Player->homing_target.x == 180.0f);
    M_TearDown();
}

TEST(character_2_aims_at_enemies_60_to_120_degrees_above_the_player)
{
    M_SetUp("targets_aim");
    Session_SetCharacter(2);
    // 45 and 135 degrees above the player, then 63 and 90.
    M_SpawnAt(292.0f, 300.0f);
    M_SpawnAt(92.0f, 300.0f);
    M_SpawnAt(242.0f, 300.0f);
    M_SpawnAt(192.0f, 100.0f);
    M_Frame();
    CHECK(g_Player->aim_target.x == 242.0f);
    CHECK(g_Player->homing_target.x == 292.0f);
    CHECK(!g_Player->target_found);
    // A boss outside the window sets only the homing target.
    ENEMY *const boss = M_SpawnAt(10.0f, 390.0f);
    boss->flags.boss = true;
    fake_PlayerState.homing_target = (VEC3) { -999.0f, -999.0f, 0.0f };
    M_Frame();
    CHECK(!g_Player->target_found);
    CHECK(g_Player->homing_target.x == 10.0f);
    CHECK(g_Player->aim_target.x == 242.0f);
    boss->move.pos = (VEC3) { 192.0f, 50.0f, 0.0f };
    M_Frame();
    CHECK(g_Player->target_found);
    CHECK(g_Player->aim_target.y == 50.0f);
    M_TearDown();
}

// Runs four frames of a strip of four boxes with flags. Returns the quads
// of the last.
static int32_t M_DrawStripOf4(ENEMY *const enemy, const uint8_t flags)
{
    enemy->trail.flags = ENEMY_TRAIL_ON | ENEMY_TRAIL_STRIP | flags;
    enemy->trail.count = 4;
    enemy->trail.step = 1;
    for (int32_t i = 0; i < 3; i++) {
        M_DrawFrame();
    }
    return M_DrawFrame();
}

TEST(narrow_strips_drop_the_boxes_whose_angles_match_their_neighbors)
{
    M_SetUp("trail_strip_narrow");
    ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f);
    // Boxes 1 and 2 match; the last box is never dropped.
    CHECK_EQ_INT(M_DrawStripOf4(enemy, ENEMY_TRAIL_NARROW), 2);
    const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(1);
    CHECK(quad->vertices[2].position.y == 100.0f + 16.0f - 4.0f + 0.5f);
    CHECK(quad->vertices[3].position.y == 100.0f + 16.0f + 4.0f + 0.5f);
    // The texture steps as if no box dropped.
    float u = 0.5f;
    for (int32_t i = 0; i < 3; i++) {
        u -= 0.5f / 3.0f;
    }
    CHECK(quad->vertices[2].uv.x == u);
    enemy->move.angle = 0.5f;
    CHECK_EQ_INT(M_DrawFrame(), 4);
    M_TearDown();
}

TEST(fading_strips_fade_along_the_trail)
{
    M_SetUp("trail_strip_fade");
    ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f);
    CHECK_EQ_INT(M_DrawStripOf4(enemy, ENEMY_TRAIL_FADE), 4);
    CHECK_EQ_INT(GfxRecorder_Quad(1)->vertices[0].color.alpha, 0xff);
    CHECK_EQ_INT(
        GfxRecorder_Quad(3)->vertices[2].color.alpha, 0xff - 0xff * 3 / 4);
    CHECK_EQ_INT(
        GfxRecorder_Quad(3)->vertices[3].color.alpha, 0xff - 0xff * 3 / 4);
    CHECK_EQ_INT(enemy->vm.color >> 24, 0xff);
    M_TearDown();
}

TEST(strips_sit_at_the_fixed_play_area_corner)
{
    M_SetUp("trail_strip_corner");
    ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f);
    fake_Playfield.area.x = 40.0f;
    fake_Playfield.area.y = 20.0f;
    CHECK_EQ_INT(M_DrawStripOf4(enemy, 0), 4);
    const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(1);
    CHECK(quad->vertices[0].position.x == 100.0f + 32.0f + 0.5f);
    CHECK(quad->vertices[0].position.y == 100.0f + 16.0f + 16.0f + 0.5f);
    M_TearDown();
}

// Runs frames until the frame count reaches frame.
static void M_FramesUntil(const int32_t frame)
{
    while (g_EnemyPool->frames.current < frame) {
        M_Frame();
    }
    CHECK_EQ_INT(g_EnemyPool->frames.current, frame);
}

TEST(the_sub_rank_grows_every_2400_less_240_per_life_frames)
{
    M_SetUp("rank_period");
    const int32_t rank = g_Session->rank.value;
    M_Frame();
    CHECK_EQ_INT(g_Session->rank.value, rank);
    M_FramesUntil(2400 - 2 * 240);
    M_Frame();
    CHECK_EQ_INT(g_Session->rank.value, rank + 1);
    M_Frame();
    CHECK_EQ_INT(g_Session->rank.value, rank + 1);
    Session_SetLives(3.0f);
    M_FramesUntil(2 * (2400 - 3 * 240));
    M_Frame();
    CHECK_EQ_INT(g_Session->rank.value, rank + 2);
    // Dialogue stops the rank and the frame count.
    const int32_t frames = g_Session->run.progress_frames;
    fake_Gui.msg_running = true;
    M_FramesUntil(3 * (2400 - 3 * 240));
    M_Frame();
    CHECK_EQ_INT(g_Session->rank.value, rank + 2);
    CHECK_EQ_INT(g_Session->run.progress_frames, frames);
    fake_Gui.msg_running = false;
    M_Frame();
    CHECK_EQ_INT(g_Session->run.progress_frames, frames + 1);
    M_TearDown();
}

TEST(a_boss_killed_outside_a_spell_card_clears_for_a_bonus)
{
    M_SetUp("death_boss_clear");
    ENEMY *const boss = M_SpawnAt(100.0f, 100.0f);
    boss->flags.boss = true;
    ENEMY *const grazeable = M_SpawnAt(150.0f, 100.0f);
    grazeable->flags.grazeable = true;
    grazeable->life = 100000;
    fake_Bullet.bonus = 500;
    m_Damage = 5;
    M_Frame();
    CHECK(!boss->flags.active);
    CHECK_EQ_INT(fake_Bullet.clear_with_bonus_count, 1);
    CHECK_EQ_INT(fake_Bullet.clear_max_bonus, 8000);
    CHECK_EQ_INT(fake_Gui.bonus_popup, 500 + 2000);
    CHECK_EQ_INT(grazeable->life, 0);
    ENEMY *const card = M_SpawnAt(100.0f, 100.0f);
    card->flags.boss = true;
    EnemyPool_StartSpellCard(0, 0, 1);
    M_Frame();
    CHECK(!card->flags.active);
    CHECK_EQ_INT(fake_Bullet.clear_with_bonus_count, 1);
    M_TearDown();
}

TEST(the_low_layer_draws_lists_0_and_1_and_the_high_layer_2_and_3)
{
    M_SetUp("draw_layers");
    const uint8_t lists[4] = { 3, 1, 2, 0 };
    for (int32_t i = 0; i < 4; i++) {
        ENEMY *const enemy = M_SpawnAt(100.0f + 50.0f * lists[i], 100.0f);
        enemy->draw_list = lists[i];
    }
    CHECK_EQ_INT(M_DrawFrame(), 4);
    for (int32_t i = 1; i < 4; i++) {
        CHECK(
            GfxRecorder_Quad(i)->vertices[0].position.x
            == GfxRecorder_Quad(i - 1)->vertices[0].position.x + 50.0f);
    }
    M_TearDown();
}
