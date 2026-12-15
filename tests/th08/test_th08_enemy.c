#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th08/fakes/fake.h"
#include "tests/th08/th08_anm_builder.h"
#include "tests/th08/th08_data.h"
#include "tests/th08/th08_ecl_builder.h"
#include "th08/anm.h"
#include "th08/data.h"
#include "th08/enemy.h"
#include "th08/game_time.h"
#include "th08/gui.h"
#include "th08/item_pool.h"
#include "th08/player.h"
#include "th08/playfield.h"
#include "th08/session.h"

#include "core/base/memory.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <string.h>

#define M_TIME_ORB_DAMAGE 27

static const TH08_DATA_FILE m_Version = { "th08_0100d.ver", "0100d" };
static char *m_Directory;
static ECL_BUILDER m_Builder;
static uint8_t m_File[ECL_BUILDER_MAX_SIZE];

static void M_WriteAnm(const char *const name)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 32.0f, 32.0f);
    AnmBuilder_End(anm, AnmBuilder_BeginScript(anm, 0));
    AnmBuilder_WriteFile(&builder, m_Directory, name);
}

static void M_ResetFakes(void)
{
    memset(&fake_Bullet, 0, sizeof(fake_Bullet));
    memset(&fake_SpellCard, 0, sizeof(fake_SpellCard));
    memset(&fake_Ecl, 0, sizeof(fake_Ecl));
    memset(&fake_Effect, 0, sizeof(fake_Effect));
    memset(&fake_Gui, 0, sizeof(fake_Gui));
    memset(&fake_GuiState, 0, sizeof(fake_GuiState));
    memset(&fake_Item, 0, sizeof(fake_Item));
    memset(&fake_Player, 0, sizeof(fake_Player));
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    fake_PlayerState.pos = (VEC3) { 192.0f, 400.0f, 0.0f };
    fake_PlayerState.homing_target = (VEC3) { -999.0f, -999.0f, 0.0f };
    fake_PlayerState.damage_per_time_orb = M_TIME_ORB_DAMAGE;
}

// Starts the pool on a file whose timelines the test built in m_Builder,
// with one empty subroutine.
static void M_Start(const char *const case_name)
{
    GfxRecorder_Start();
    m_Directory = TestDir_Prepare(case_name);
    Th08Data_WriteArchive(m_Directory, &m_Version, 1);
    Th08Data_WriteMusic(m_Directory, nullptr, 0);
    M_WriteAnm("enemy.anm");
    M_WriteAnm("stg1enm.anm");
    if (m_Builder.sub_count == 0) {
        EclBuilder_BeginSub(&m_Builder);
    }
    if (m_Builder.timeline_count == 0) {
        EclBuilder_BeginTimeline(&m_Builder);
    }
    const size_t size = EclBuilder_Build(&m_Builder, m_File);
    Th08Data_WriteFile(m_Directory, "ecldata1.ecl", m_File, size);
    CHECK(Result_Log(Th08Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    Random_Seed(77);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    Playfield_Reset();
    Session_Reset();
    Session_SetUpGauge();
    Session_SetStage(STAGE_1);
    Session_SetDifficulty(0);
    Session_SetLives(2.0f);
    Playfield_Update();
    GameTime_Resume();
    M_ResetFakes();
    CHECK(Result_Log(EnemyPool_Register(), LOG_LEVEL_ERROR));
}

static void M_SetUp(const char *const case_name)
{
    EclBuilder_Init(&m_Builder);
    M_Start(case_name);
}

static void M_TearDown(void)
{
    EnemyPool_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th08Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_Frame(void)
{
    Chain_RunCalc();
}

// Spawns an enemy at x, y with life and a sprite, which keeps it shown.
static ENEMY *M_SpawnAt(const float x, const float y, const int32_t life)
{
    ENEMY *const enemy =
        EnemyPool_Spawn(0, (VEC3) { x, y, 0.0f }, life, -2, 10, false);
    Anm_SetSprite(&enemy->vm, ENEMY_FIRST_SCRIPT);
    return enemy;
}

static void M_Spawn(
    const int32_t timeline, const int32_t time, const int16_t opcode,
    const uint8_t mask, const float x)
{
    const uint32_t words[7] = {
        0, EclBuilder_Float(x), EclBuilder_Float(100.0f), 50, (uint32_t)-2, 30,
        3,
    };
    EclBuilder_Entry(&m_Builder, timeline, time, opcode, mask, 8 + 28, words);
}

static int32_t M_CountActive(void)
{
    int32_t count = 0;
    for (int32_t i = 0; i < ENEMY_COUNT; i++) {
        count += g_EnemyPool->enemies[i].flags.active ? 1 : 0;
    }
    return count;
}

TEST(spawns_start_from_the_template_with_the_given_life_and_score)
{
    M_SetUp("spawn");
    ENEMY *const first = M_SpawnAt(100.0f, 100.0f, 40);
    ENEMY *const second =
        EnemyPool_Spawn(0, (VEC3) { 0.0f, 0.0f, 0.0f }, -1, 0x1ff, -1, true);
    CHECK_EQ_INT(first->index, 0);
    CHECK_EQ_INT(second->index, 1);
    CHECK_EQ_INT(first->life, 40);
    CHECK_EQ_INT(first->max_life, 40);
    CHECK_EQ_INT(first->callbacks.phase_life, 40);
    CHECK_EQ_INT(first->score, 10);
    CHECK_EQ_INT(second->life, 1);
    CHECK_EQ_INT(second->score, 100);
    CHECK_EQ_INT(second->death.item, -1);
    CHECK(second->flags.mirrored);
    CHECK_EQ_INT(second->time_orb_damage, M_TIME_ORB_DAMAGE);
    CHECK(second->hitbox_size.x == 24.0f);
    CHECK(!g_EnemyPool->spawn_failed);
    CHECK_EQ_INT(fake_Ecl.start_count, 2);
    CHECK_EQ_INT(fake_Ecl.run_count, 2);
    M_TearDown();
}

TEST(an_enemy_that_emits_sparks_sparks_in_its_first_frame)
{
    M_SetUp("first_spark");
    ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f, 10);
    enemy->flags.follows_youkai = true;
    enemy->flags.emits_sparks = true;
    M_Frame();
    CHECK_EQ_INT(fake_Effect.spawn_count, 1);
    CHECK_EQ_INT(fake_Effect.spawns[0].type, 0x26);
    M_Frame();
    CHECK_EQ_INT(fake_Effect.spawn_count, 1);
    M_Frame();
    CHECK_EQ_INT(fake_Effect.spawn_count, 2);
    M_TearDown();
}

static ECL_RUN M_EndScript(ENEMY *const enemy)
{
    return ECL_RUN_DELETE;
}

TEST(a_script_that_ends_in_its_first_frame_fails_the_spawn)
{
    M_SetUp("spawn_ended");
    fake_Ecl.on_run = M_EndScript;
    const ENEMY *const ended = M_SpawnAt(100.0f, 100.0f, 1);
    CHECK(g_EnemyPool->spawn_failed);
    CHECK(ended == &g_EnemyPool->enemies[0]);
    CHECK(!ended->flags.active);
    fake_Ecl.on_run = nullptr;
    const ENEMY *const next = M_SpawnAt(100.0f, 100.0f, 1);
    CHECK(!g_EnemyPool->spawn_failed);
    CHECK_EQ_INT(next->index, 0);
    M_TearDown();
}

TEST(an_ended_script_despawns_its_enemy)
{
    M_SetUp("script_ended");
    ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f, 1);
    enemy->flags.hit_by_shots = false;
    M_Frame();
    CHECK(enemy->flags.active);
    fake_Ecl.on_run = M_EndScript;
    M_Frame();
    CHECK(!enemy->flags.active);
    CHECK_EQ_INT(fake_Ecl.run_count, 3);
    M_TearDown();
}

TEST(spawns_without_a_free_slot_return_a_spare_and_mark_the_failure)
{
    M_SetUp("spawn_full");
    for (int32_t i = 0; i < ENEMY_COUNT; i++) {
        M_SpawnAt(100.0f, 100.0f, 1);
    }
    const ENEMY *const spare = M_SpawnAt(100.0f, 100.0f, 1);
    CHECK(g_EnemyPool->spawn_failed);
    CHECK(
        spare < &g_EnemyPool->enemies[0]
        || spare >= &g_EnemyPool->enemies[ENEMY_COUNT]);
    M_TearDown();
}

TEST(timelines_spawn_on_the_difficulty_and_hold_while_a_boss_is_present)
{
    EclBuilder_Init(&m_Builder);
    EclBuilder_BeginSub(&m_Builder);
    const int32_t timeline = EclBuilder_BeginTimeline(&m_Builder);
    M_Spawn(timeline, 0, ECL_TIMELINE_SPAWN, 1, 10.0f);
    M_Spawn(timeline, 0, ECL_TIMELINE_SPAWN, 2, 20.0f);
    M_Spawn(timeline, 1, ECL_TIMELINE_SPAWN, 1, 30.0f);
    M_Spawn(timeline, 1, ECL_TIMELINE_SPAWN_ALWAYS, 1, 40.0f);
    M_Spawn(timeline, 2, ECL_TIMELINE_SPAWN_ITEMS_MIRRORED, 1, 50.0f);
    M_Start("timeline_spawn");
    M_Frame();
    CHECK_EQ_INT(M_CountActive(), 1);
    CHECK(g_EnemyPool->enemies[0].move.pos.x == 10.0f);
    fake_GuiState.boss.present = true;
    M_Frame();
    CHECK_EQ_INT(M_CountActive(), 2);
    CHECK(g_EnemyPool->enemies[1].move.pos.x == 40.0f);
    fake_GuiState.boss.present = false;
    M_Frame();
    const ENEMY *const items = &g_EnemyPool->enemies[2];
    CHECK(items->flags.active && items->flags.mirrored);
    CHECK_EQ_INT(items->death.item, -1);
    CHECK_EQ_INT(items->death.point_items, -2);
    CHECK_EQ_INT(items->death.power_items, 30);
    M_TearDown();
}

TEST(a_timeline_waits_for_the_signal_of_another)
{
    EclBuilder_Init(&m_Builder);
    EclBuilder_BeginSub(&m_Builder);
    const int32_t waits = EclBuilder_BeginTimeline(&m_Builder);
    const int32_t signals = EclBuilder_BeginTimeline(&m_Builder);
    const uint32_t five[7] = { 5 };
    EclBuilder_Entry(
        &m_Builder, waits, 0, ECL_TIMELINE_WAIT_SIGNAL, 0xf, 12, five);
    M_Spawn(waits, 0, ECL_TIMELINE_SPAWN, 0xf, 10.0f);
    EclBuilder_Entry(
        &m_Builder, signals, 3, ECL_TIMELINE_SIGNAL, 0xf, 12, five);
    M_Start("timeline_signal");
    for (int32_t i = 0; i < 4; i++) {
        M_Frame();
        CHECK_EQ_INT(M_CountActive(), 0);
    }
    M_Frame();
    CHECK_EQ_INT(M_CountActive(), 1);
    for (int32_t i = 0; i < ENEMY_SIGNAL_COUNT; i++) {
        CHECK_EQ_INT(g_EnemyPool->signals[i], -1);
    }
    M_TearDown();
}

TEST(the_open_continue_entry_opens_the_continue_menu)
{
    EclBuilder_Init(&m_Builder);
    EclBuilder_BeginSub(&m_Builder);
    const int32_t timeline = EclBuilder_BeginTimeline(&m_Builder);
    const uint32_t none[7] = { 0 };
    EclBuilder_Entry(
        &m_Builder, timeline, 1, ECL_TIMELINE_OPEN_CONTINUE, 0xf, 12, none);
    M_Start("timeline_open_continue");
    M_Frame();
    CHECK(!g_Session->run.out_of_lives);
    M_Frame();
    CHECK(g_Session->run.out_of_lives);
    M_TearDown();
}

TEST(shots_deal_at_most_70_and_score_a_fifth_of_it)
{
    M_SetUp("damage");
    ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f, 500);
    fake_Player.damage = 100;
    M_Frame();
    CHECK_EQ_INT(enemy->life, 430);
    CHECK_EQ_INT(enemy->last_damage, 70);
    CHECK_EQ_INT((int32_t)g_Session->score.value, 14);
    CHECK(enemy->vm.use_color2);
    enemy->extra_hitbox_size = (VEC3) { 8.0f, 8.0f, 0.0f };
    fake_Player.damage = 17;
    M_Frame();
    CHECK_EQ_INT(enemy->last_damage, 27);
    M_TearDown();
}

TEST(shots_hit_the_boss_anywhere_while_the_last_spell_asks)
{
    M_SetUp("damage");
    ENEMY *const boss = M_SpawnAt(100.0f, 100.0f, 500);
    EnemyPool_AssignBoss(0, boss);
    M_Frame();
    const int32_t tests = fake_Player.damage_count;
    Session_SetBossHitAnywhere(true);
    M_Frame();
    CHECK_EQ_INT(fake_Player.damage_count - tests, tests + 1);
    Session_SetBossHitAnywhere(false);
    M_TearDown();
}

TEST(spell_cards_take_a_seventh_and_invulnerable_bosses_a_ninth)
{
    M_SetUp("damage_spell");
    ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f, 500);
    fake_SpellCard.state.active = true;
    fake_Player.damage = 63;
    M_Frame();
    CHECK_EQ_INT(enemy->last_damage, 9);
    fake_SpellCard.state.active = false;
    enemy->flags.boss = true;
    Timer_Set(&enemy->invulnerable_timer, 10);
    M_Frame();
    CHECK_EQ_INT(enemy->last_damage, 7);
    enemy->flags.boss = false;
    M_Frame();
    CHECK_EQ_INT(enemy->last_damage, 0);
    M_TearDown();
}

// Makes follower follow leader, as the scripts link them.
static void M_Follow(ENEMY *const leader, ENEMY *const follower)
{
    follower->followers.leader = leader;
    follower->followers.prev = leader;
    follower->followers.next = leader->followers.next;
    if (leader->followers.next != nullptr) {
        leader->followers.next->followers.prev = follower;
    }
    leader->followers.next = follower;
    leader->followers.count++;
}

TEST(followers_pass_half_their_damage_to_the_leader_above_its_callbacks)
{
    M_SetUp("followers_share");
    ENEMY *const follower = M_SpawnAt(100.0f, 100.0f, 500);
    ENEMY *const leader = M_SpawnAt(300.0f, 100.0f, 520);
    leader->flags.hit_by_shots = false;
    leader->callbacks.life[0] = 500;
    M_Follow(leader, follower);
    fake_Player.damage = 30;
    M_Frame();
    CHECK_EQ_INT(follower->life, 470);
    CHECK_EQ_INT(leader->life, 505);
    M_Frame();
    CHECK_EQ_INT(leader->life, 500);
    M_TearDown();
}

TEST(a_dying_leader_collects_its_followers_into_time_orbs)
{
    M_SetUp("followers_collect");
    ENEMY *const leader = M_SpawnAt(100.0f, 100.0f, 1);
    ENEMY *const follower = M_SpawnAt(200.0f, 100.0f, 100);
    follower->flags.hit_by_shots = false;
    leader->flags.hit_by_shots = false;
    M_Follow(leader, follower);
    fake_Item.gauge_hold = 7;
    leader->life = 0;
    M_Frame();
    CHECK(!leader->flags.active);
    CHECK(leader->flags.has_died);
    CHECK(follower->followers.leader == nullptr);
    CHECK(leader->followers.next == nullptr);
    // 12 orbs for one follower of a team, 2 for the leader's count, and
    // the follower's own drop with no boss.
    CHECK_EQ_INT(fake_Item.spawn_count, 12 + 2 + 1);
    CHECK_EQ_INT(fake_Item.spawns[0].type, ITEM_TIME_ORB);
    CHECK_EQ_INT(fake_Item.spawns[0].state, ITEM_RISING);
    CHECK_EQ_INT(fake_Item.spawns[12].type, ITEM_POWER_POINT);
    CHECK_EQ_INT(fake_Item.spawns[13].state, ITEM_HOMING);
    CHECK_EQ_INT(follower->death.item, -2);
    CHECK_EQ_INT(fake_Item.gauge_hold, 0);
    // The released follower dies in the next update, without a sound.
    CHECK(follower->flags.released);
    M_Frame();
    CHECK(!follower->flags.active);
    M_TearDown();
}

TEST(a_dying_follower_holds_the_gauge_off_time_orbs)
{
    M_SetUp("followers_collect");
    ENEMY *const leader = M_SpawnAt(100.0f, 100.0f, 100);
    ENEMY *const follower = M_SpawnAt(200.0f, 100.0f, 1);
    follower->flags.hit_by_shots = false;
    leader->flags.hit_by_shots = false;
    M_Follow(leader, follower);
    follower->life = 0;
    M_Frame();
    CHECK(!follower->flags.active);
    CHECK_EQ_INT(fake_Item.gauge_hold, 50);
    M_TearDown();
}

TEST(a_life_callback_kills_the_others_and_shields_the_player_for_a_boss)
{
    M_SetUp("life_callback");
    ENEMY *const boss = M_SpawnAt(100.0f, 100.0f, 1000);
    ENEMY *const other = M_SpawnAt(200.0f, 100.0f, 1000);
    other->flags.hit_by_shots = false;
    other->script.death_sub = 0;
    EnemyPool_AssignBoss(0, boss);
    boss->flags.boss = true;
    boss->callbacks.life[1] = 900;
    boss->callbacks.life_sub[1] = 5;
    boss->callbacks.time = 600;
    fake_Player.damage = 60;
    M_Frame();
    CHECK_EQ_INT(boss->callbacks.proximity, 3);
    M_Frame();
    CHECK_EQ_INT(boss->life, 880);
    fake_Player.damage = 0;
    M_Frame();
    CHECK_EQ_INT(boss->life, 900);
    CHECK_EQ_INT(boss->callbacks.life[1], -1);
    CHECK_EQ_INT(boss->callbacks.time, -1);
    CHECK_EQ_INT(boss->callbacks.phase_life, 900);
    CHECK_EQ_INT(boss->callbacks.phase_seconds_left, 9);
    CHECK_EQ_INT(fake_Player.invulnerable_frames, 70);
    CHECK_EQ_INT(other->script.death_sub, -1);
    CHECK(!other->flags.active);
    // The spawns, the callback, then the death of the other.
    CHECK_EQ_INT(fake_Ecl.start_count, 4);
    CHECK_EQ_INT(fake_Ecl.starts[2], 5);
    CHECK_EQ_INT(fake_Ecl.starts[3], 0);
    M_TearDown();
}

TEST(the_timer_callback_drops_a_boss_to_its_highest_life_callback)
{
    M_SetUp("timer_callback");
    ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f, 1000);
    enemy->flags.hit_by_shots = false;
    enemy->flags.boss = true;
    EnemyPool_AssignBoss(0, enemy);
    enemy->callbacks.life[0] = 200;
    enemy->callbacks.life[2] = 600;
    enemy->callbacks.time = 2;
    enemy->callbacks.time_sub = 4;
    enemy->script.death_sub = 3;
    for (int32_t i = 0; i < 3; i++) {
        M_Frame();
    }
    CHECK_EQ_INT(enemy->life, 600);
    CHECK_EQ_INT(enemy->callbacks.life[2], -1);
    CHECK_EQ_INT(enemy->callbacks.life[0], 200);
    CHECK_EQ_INT(enemy->callbacks.time_sub, 3);
    CHECK_EQ_INT(fake_Ecl.start_count, 2);
    CHECK_EQ_INT(fake_Ecl.starts[1], 4);
    CHECK_EQ_INT(fake_Bullet.clear_count, 1);
    CHECK_EQ_INT(fake_Player.invulnerable_frames, 70);
    M_TearDown();
}

TEST(dead_enemies_score_drop_their_items_and_move_the_gauge)
{
    M_SetUp("death");
    ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f, 1);
    enemy->flags.hit_by_shots = false;
    enemy->death.item = ITEM_BOMB;
    enemy->death.point_items = 2;
    enemy->death.effect = 1;
    enemy->script.death_sub = 6;
    const int16_t gauge = g_Session->gauge.value;
    fake_PlayerState.move.focused = 1;
    enemy->life = 0;
    M_Frame();
    CHECK(!enemy->flags.active);
    CHECK_EQ_INT(fake_Ecl.starts[fake_Ecl.start_count - 1], 6);
    CHECK_EQ_INT(enemy->script.death_sub, -1);
    CHECK_EQ_INT((int32_t)g_Session->score.value, 1);
    CHECK_EQ_INT(fake_Item.spawns[0].type, ITEM_BOMB);
    CHECK_EQ_INT(fake_Item.spawns[1].type, ITEM_POINT);
    CHECK_EQ_INT(fake_Item.spawns[2].type, ITEM_POINT);
    CHECK_EQ_INT(enemy->death.point_items, 0);
    CHECK(g_Session->gauge.value >= gauge);
    // The item's particles, then the death effect and its particles.
    CHECK_EQ_INT(fake_Effect.spawn_count, 3);
    M_TearDown();
}

TEST(the_drop_table_drops_for_every_third_enemy)
{
    M_SetUp("drop_table");
    const int32_t counter = g_EnemyPool->drops.counter;
    for (int32_t i = 0; i < 3; i++) {
        ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f, 1);
        enemy->flags.hit_by_shots = false;
        enemy->death.item = -1;
        enemy->life = 0;
        M_Frame();
    }
    CHECK_EQ_INT(fake_Item.spawn_count, 1);
    CHECK_EQ_INT(g_EnemyPool->drops.counter, counter + 3);
    M_TearDown();
}

TEST(surviving_enemies_keep_one_life_and_shield_the_player)
{
    M_SetUp("survive");
    ENEMY *const enemy = M_SpawnAt(100.0f, 100.0f, 1);
    enemy->flags.hit_by_shots = false;
    enemy->flags.death = ENEMY_DEATH_SURVIVE;
    enemy->flags.halted_by_bomb = true;
    fake_GuiState.boss.present = true;
    enemy->life = 0;
    M_Frame();
    CHECK(enemy->flags.active);
    CHECK_EQ_INT(enemy->life, 1);
    CHECK(!enemy->flags.takes_damage);
    CHECK(!enemy->flags.halted_by_bomb);
    CHECK_EQ_INT(enemy->flags.death, ENEMY_DEATH_REMOVE);
    CHECK(!fake_GuiState.boss.present);
    CHECK_EQ_INT(fake_Player.invulnerable_frames, 90);
    M_TearDown();
}

TEST(undying_enemies_never_die_and_bonus_clears_spare_them)
{
    M_SetUp("undying");
    ENEMY *const undying = M_SpawnAt(100.0f, 100.0f, 1);
    ENEMY *const grazeable = M_SpawnAt(200.0f, 100.0f, 50);
    undying->flags.undying = true;
    grazeable->flags.grazeable = true;
    CHECK_EQ_INT(EnemyPool_ClearForBonus(2010, 5), 5 + 2000);
    CHECK_EQ_INT(undying->life, 1);
    CHECK_EQ_INT(grazeable->life, 0);
    CHECK_EQ_INT(fake_Item.spawns[0].type, ITEM_STAR);
    undying->life = 0;
    undying->flags.hit_by_shots = false;
    M_Frame();
    CHECK(undying->flags.active);
    M_TearDown();
}

TEST(the_homing_enemy_is_the_highest_near_the_player_and_leaves_with_it)
{
    M_SetUp("homing");
    M_SpawnAt(150.0f, 300.0f, 100);
    ENEMY *const highest = M_SpawnAt(200.0f, 50.0f, 100);
    M_SpawnAt(50.0f, 20.0f, 100);
    M_Frame();
    CHECK(g_Player->homing_enemy == highest);
    CHECK(g_Player->homing_target.y == 300.0f);
    Enemy_Despawn(highest);
    CHECK(!highest->flags.active);
    CHECK(g_Player->homing_enemy == nullptr);
    M_TearDown();
}

TEST(despawning_a_boss_frees_its_slot)
{
    M_SetUp("despawn_boss");
    ENEMY *const boss = M_SpawnAt(100.0f, 100.0f, 100);
    boss->flags.boss = true;
    boss->boss_index = 1;
    EnemyPool_AssignBoss(1, boss);
    CHECK(g_Session->fight.boss);
    Enemy_Despawn(boss);
    CHECK(g_EnemyPool->bosses[1] == nullptr);
    CHECK(!boss->flags.boss);
    CHECK(!g_Session->fight.boss);
    M_TearDown();
}

TEST(enemies_go_to_the_draw_list_they_name_last_first)
{
    M_SetUp("draw_lists");
    ENEMY *const first = M_SpawnAt(100.0f, 100.0f, 100);
    ENEMY *const second = M_SpawnAt(120.0f, 100.0f, 100);
    ENEMY *const high = M_SpawnAt(140.0f, 100.0f, 100);
    high->draw_list = ENEMY_DRAW_HIGH;
    M_Frame();
    CHECK(g_EnemyPool->draw_lists[ENEMY_DRAW_LOW] == second);
    CHECK(second->next_drawn == first);
    CHECK(g_EnemyPool->draw_lists[ENEMY_DRAW_HIGH] == high);
    Chain_RunDraw();
    M_TearDown();
}
