#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_anm_builder.h"
#include "tests/th095/th095_data.h"
#include "tests/th095/th095_ecl_builder.h"
#include "tests/th095/th095_player_data.h"
#include "th095/anm.h"
#include "th095/bullet_pool.h"
#include "th095/enemy/ecl/file.h"
#include "th095/enemy/ecl/vars.h"
#include "th095/enemy/pool.h"
#include "th095/game_time.h"
#include "th095/item_pool.h"
#include "th095/player.h"
#include "th095/session.h"
#include "th095/spell_card.h"

#include "core/base/memory.h"
#include "stg/chain.h"

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };

static char *m_Directory;

// Writes b as ecl1_a.ecl beside enm1.anm, and loads and registers the
// pool with them.
static void M_Start(const char *const name, const ECL_BUILDER *const b)
{
    m_Directory = TestDir_Prepare(name);
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    ANM_BUILDER anm;
    AnmBuilder_Init(&anm);
    AnmBuilder_Add(&anm, 16, 16, "@");
    AnmBuilder_WriteFile(&anm, m_Directory, "enm1.anm");
    EclBuilder_WriteFile(b, m_Directory, "ecl1_a.ecl");
    Th095PlayerData_Write(m_Directory, TH095_PLAYER_SHT_SIZE);
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Session_Reset();
    PlayerCamera_SetPhotoLimit(0);
    CHECK(Result_Log(EnemyPool_Load(1, "ecl1_a.ecl"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(EnemyPool_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(
        Anm_Load(PLAYER_EFFECT_ANM_SLOT, "bullet.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(BulletPool_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(ItemPool_Register(), LOG_LEVEL_ERROR));
}

static void M_Stop(void)
{
    ItemPool_Remove();
    BulletPool_Remove();
    EnemyPool_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

TEST(the_timeline_spawns_an_enemy_that_runs_until_it_deletes_itself)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    const uint32_t speed = EclBuilder_Float(2.0f);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_POS, 0, EclBuilder_Float(1.5f), 0);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_PHOTO_LIMIT, 0, 3);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_PHOTO_TARGET, 0, 0);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_TIME_LIMIT, 0, 600);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_MOTION, 0, 0, speed);
    ECL_BUILDER_INSTR(&b, sub, 2, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 10.0f, 20.0f);
    M_Start("spawn", &b);
    Chain_RunCalc();
    CHECK(g_EnemyPool->count == 1);
    const ENEMY *const enemy = &g_EnemyPool->enemies[0];
    CHECK(g_EnemyPool->photo_targets[0] == enemy);
    CHECK(g_PlayerCamera->photo_limit == 3);
    CHECK(g_Session->time_left.current == 600);
    CHECK(enemy->pos.x == 3.5f);
    CHECK(enemy->pos.y == 0.0f);
    Chain_RunCalc();
    CHECK(g_EnemyPool->count == 0);
    M_Stop();
}

TEST(the_timeout_restarts_the_boss_on_its_timeout_subroutine)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t main = EclBuilder_BeginSub(&b);
    const int32_t timeout = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, main, 0, ECL_OP_SET_PHOTO_TARGET, 0, 0);
    ECL_BUILDER_INSTR(
        &b, main, 0, ECL_OP_SET_SLOT, 0, (uint32_t)timeout, ECL_SLOT_TIMEOUT);
    ECL_BUILDER_INSTR(&b, main, 100, ECL_OP_DELETE, 0, 0);
    ECL_BUILDER_INSTR(&b, timeout, 0, ECL_OP_SET_PHOTO_LIMIT, 0, 5);
    ECL_BUILDER_INSTR(&b, timeout, 1, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, main, 0.0f, 0.0f);
    M_Start("timeout", &b);
    Chain_RunCalc();
    CHECK(g_PlayerCamera->photo_limit == 0);
    EnemyPool_RestartPhotoTargets(ECL_SLOT_TIMEOUT);
    Chain_RunCalc();
    CHECK(g_PlayerCamera->photo_limit == 5);
    Chain_RunCalc();
    CHECK(g_EnemyPool->count == 0);
    M_Stop();
}

TEST(a_spawned_enemy_takes_the_variables_of_its_spawner)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t main = EclBuilder_BeginSub(&b);
    const int32_t minion = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, main, 0, ECL_OP_SET_INT, 1, ECL_VAR_INT_0, 7);
    ECL_BUILDER_INSTR(&b, main, 0, ECL_OP_SPAWN, 0, (uint32_t)minion);
    ECL_BUILDER_INSTR(&b, main, 5, ECL_OP_DELETE, 0, 0);
    ECL_BUILDER_INSTR(&b, minion, 5, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, main, 10.0f, 20.0f);
    M_Start("spawn_op", &b);
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->count, 2);
    const ENEMY *const spawned = &g_EnemyPool->enemies[1];
    CHECK_EQ_INT(spawned->script.main.sub, minion);
    CHECK_EQ_INT(spawned->script.main.vars.ints[0], 7);
    CHECK(spawned->pos.x == 10.0f);
    CHECK(spawned->pos.y == 20.0f);
    M_Stop();
}

TEST(clear_enemies_spares_the_photo_targets)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t main = EclBuilder_BeginSub(&b);
    const int32_t minion = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, main, 0, ECL_OP_SET_PHOTO_TARGET, 0, 0);
    ECL_BUILDER_INSTR(&b, main, 0, ECL_OP_SPAWN, 0, (uint32_t)minion);
    // The spawn runs the first frame of the boss, and the calc its second.
    ECL_BUILDER_INSTR(&b, main, 2, ECL_OP_CLEAR_ENEMIES, 0, 0);
    ECL_BUILDER_INSTR(&b, main, 5, ECL_OP_DELETE, 0, 0);
    ECL_BUILDER_INSTR(&b, minion, 5, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, main, 0.0f, 0.0f);
    M_Start("clear", &b);
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->count, 2);
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->count, 1);
    CHECK(g_EnemyPool->photo_targets[0] == &g_EnemyPool->enemies[0]);
    M_Stop();
}

static int32_t M_CountBullets(const BULLET_STATE state)
{
    int32_t count = 0;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        count += g_BulletPool->bullets[i].state == state;
    }
    return count;
}

TEST(a_ring_opcode_fires_from_the_enemy_plus_the_shot_offset)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    const uint32_t offset = EclBuilder_Float(5.0f);
    const uint32_t speed = EclBuilder_Float(2.0f);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_SHOT_OFFSET, 0, 0, offset);
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_FIRE_RING, 0, 1 | (2 << 16), 3, 1, speed, 0, 0, 0,
        0);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 10.0f, 20.0f);
    M_Start("fire_ring", &b);
    Chain_RunCalc();
    CHECK_EQ_INT(M_CountBullets(BULLET_FLYING), 3);
    const BULLET *const bullet = &g_BulletPool->bullets[0];
    CHECK_EQ_INT(bullet->type, 1);
    CHECK_EQ_INT(bullet->color, 2);
    CHECK(bullet->speed == 2.0f);
    // It moved by its velocity in the calc that fired it.
    CHECK(bullet->pos.x == 12.0f);
    CHECK(bullet->pos.y == 25.0f);
    M_Stop();
}

TEST(the_shot_command_and_sound_opcodes_go_with_the_next_pattern)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    const uint32_t accel = EclBuilder_Float(0.5f);
    const uint32_t keep = EclBuilder_Float(-999.0f);
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_SET_SHOT_COMMAND, 0, 0, BULLET_FLAG_ACCELERATE, 0,
        10, 0, accel, keep);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_SHOT_SOUND, 0, 3, 4);
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_FIRE_RING, 0, 0, 1, 1, 0, 0, 0, 0,
        BULLET_FLAG_ACCELERATE);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 10.0f, 20.0f);
    M_Start("shot_command", &b);
    Chain_RunCalc();
    const ENEMY *const enemy = &g_EnemyPool->enemies[0];
    // The pattern's flags replace the sound's flag.
    CHECK(enemy->shooter.flags == BULLET_FLAG_ACCELERATE);
    CHECK_EQ_INT(enemy->shooter.sound, 3);
    const BULLET *const bullet = &g_BulletPool->bullets[0];
    CHECK_EQ_INT(bullet->sound, 4);
    CHECK(bullet->running == BULLET_FLAG_ACCELERATE);
    CHECK(bullet->speed == 0.5f);
    M_Stop();
}

TEST(the_interval_fires_the_held_pattern_again)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_HOLD_FIRE, 0, 0);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_INTERVAL, 0, 2);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_FIRE_RING, 0, 0, 1, 1, 0, 0, 0, 0, 0);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 10.0f, 20.0f);
    M_Start("interval", &b);
    // The calc that spawns the enemy runs its frames 0 and 1.
    Chain_RunCalc();
    CHECK_EQ_INT(M_CountBullets(BULLET_FLYING), 1);
    Chain_RunCalc();
    CHECK_EQ_INT(M_CountBullets(BULLET_FLYING), 1);
    Chain_RunCalc();
    CHECK_EQ_INT(M_CountBullets(BULLET_FLYING), 2);
    M_Stop();
}

TEST(clear_bullets_fades_them_all)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_FIRE_RING, 0, 0, 2, 1, 0, 0, 0, 0, 0);
    ECL_BUILDER_INSTR(&b, sub, 2, ECL_OP_CLEAR_BULLETS, 0, 0);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 10.0f, 20.0f);
    M_Start("clear_bullets", &b);
    Chain_RunCalc();
    Chain_RunCalc();
    CHECK_EQ_INT(M_CountBullets(BULLET_FADING), 2);
    M_Stop();
}

TEST(function_1_spawns_no_enemy_at_bullets_under_64_pixels_wide)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_FIRE_RING, 0, 0, 2, 1, 0, 0, 0, 0, 0);
    ECL_BUILDER_INSTR(&b, sub, 2, ECL_OP_CALL_FUNC, 0, 1);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 10.0f, 20.0f);
    M_Start("narrow_bullets", &b);
    // The call runs in the third calc; the test's bullets are 16 pixels
    // wide.
    for (int32_t i = 0; i < 3; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(M_CountBullets(BULLET_FLYING), 2);
    CHECK_EQ_INT(g_EnemyPool->count, 1);
    M_Stop();
}

TEST(function_1_spawns_an_enemy_on_sub_0_at_each_wide_bullet)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t minion = EclBuilder_BeginSub(&b);
    const int32_t main = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, minion, 20, ECL_OP_DELETE, 0, 0);
    ECL_BUILDER_INSTR(&b, main, 0, ECL_OP_FIRE_RING, 0, 0, 2, 1, 0, 0, 0, 0, 0);
    ECL_BUILDER_INSTR(&b, main, 2, ECL_OP_CALL_FUNC, 0, 1);
    ECL_BUILDER_INSTR(&b, main, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, main, 10.0f, 20.0f);
    M_Start("wide_bullets", &b);
    // Widens the sprite of every test bullet to 64 pixels.
    Anm_GetFile(PLAYER_EFFECT_ANM_SLOT)->sprites[0].width = 64.0f;
    for (int32_t i = 0; i < 3; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(M_CountBullets(BULLET_FLYING), 2);
    CHECK_EQ_INT(g_EnemyPool->count, 3);
    for (int32_t i = 1; i < 3; i++) {
        const ENEMY *const spawned = &g_EnemyPool->enemies[i];
        CHECK_EQ_INT(spawned->script.main.sub, minion);
        CHECK_EQ_INT(spawned->life, 1);
        CHECK(spawned->pos.x == 10.0f);
        CHECK(spawned->pos.y == 20.0f);
    }
    M_Stop();
}

TEST(a_photo_drops_items_from_an_enemy_and_removes_it_two_updates_on)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, sub, 1000, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 0.0f, 100.0f);
    EclBuilder_Spawn(&b, 0, sub, 150.0f, 100.0f);
    M_Start("photograph", &b);
    Chain_RunCalc();
    CHECK(g_EnemyPool->count == 2);
    const VEC3 center = { 0.0f, 100.0f, 0.0f };
    const VEC3 size = { 64.0f, 48.0f, 0.0f };
    CHECK_EQ_INT(EnemyPool_PhotographRect(center, size), 1);
    for (int32_t i = 0; i < 5; i++) {
        CHECK(g_ItemPool->items[i].active);
    }
    CHECK(!g_ItemPool->items[5].active);
    CHECK_EQ_INT(EnemyPool_PhotographRect(center, size), 0);
    Chain_RunCalc();
    CHECK(g_EnemyPool->count == 2);
    Chain_RunCalc();
    CHECK(g_EnemyPool->count == 1);
    CHECK(!g_EnemyPool->enemies[0].flags.active);
    M_Stop();
}

// Opcode 104 names the card "AB" in 12 words, each byte XORed with 0xaa;
// its timer counts the time left and follows the enemy, and opcode 105
// ends the card and removes the timer.
TEST(a_spell_card_runs_a_timer_that_follows_its_enemy)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    const uint32_t speed = EclBuilder_Float(1.0f);
    const uint32_t key = 0xaaaaaaaau;
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_TIME_LIMIT, 0, 600);
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_START_SPELL_CARD, 0, 0x4241u ^ key, key, key, key,
        key, key, key, key, key, key, key, key);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_MOTION, 0, 0, speed);
    ECL_BUILDER_INSTR(&b, sub, 4, ECL_OP_END_SPELL_CARD, 0, 0);
    ECL_BUILDER_INSTR(&b, sub, 6, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 10.0f, 20.0f);
    M_Start("spell", &b);
    Chain_RunCalc();
    const ENEMY *const enemy = &g_EnemyPool->enemies[0];
    CHECK_EQ_STR(g_SpellCard->name, "AB");
    CHECK_EQ_INT(g_SpellCard->state, SPELL_CARD_ACTIVE);
    const ANM_VM *const timer = Anm_Find(enemy->attached_effect);
    CHECK(timer != nullptr);
    CHECK_EQ_INT(timer->script_index, 0xd2);
    CHECK_EQ_INT(timer->int_vars[4], 600);
    // Each update eases it 0.07 of the way to the enemy, which moves.
    const float before = timer->pos_offset.x;
    Chain_RunCalc();
    const float goal = Player_ToScreen(enemy->pos).x;
    CHECK(goal != before);
    CHECK(timer->pos_offset.x == (goal - before) * 0.07f + before);
    for (int32_t i = 0; i < 4; i++) {
        Chain_RunCalc();
    }
    CHECK(enemy->attached_effect == 0);
    CHECK_EQ_INT(g_SpellCard->state, SPELL_CARD_FINISHING);
    SpellCard_Remove();
    M_Stop();
}
