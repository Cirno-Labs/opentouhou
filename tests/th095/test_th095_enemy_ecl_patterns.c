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
#include "th095/laser_pool.h"
#include "th095/player.h"
#include "th095/render.h"
#include "th095/session.h"
#include "th095/stage.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "stg/chain.h"

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };

static char *m_Directory;

// Writes b as ecl1_a.ecl beside enm1.anm, whose scripts 0 and 1 show
// sprite 0 and hold, and loads and registers the pool with them.
static void M_Start(const char *const name, const ECL_BUILDER *const b)
{
    m_Directory = TestDir_Prepare(name);
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    ANM_BUILDER anm;
    AnmBuilder_Init(&anm);
    ANM_BUILDER_ANM *const enm = AnmBuilder_Add(&anm, 16, 16, "@");
    AnmBuilder_AddSprite(enm, 0, 0.0f, 0.0f, 16.0f, 16.0f);
    const uint32_t sprite[1] = { 0 };
    for (int32_t id = 0; id < 2; id++) {
        const int32_t script = AnmBuilder_BeginScript(enm, id);
        AnmBuilder_Instr(enm, script, 3, 0, 0, sprite, 1);
        AnmBuilder_Instr(enm, script, 63, 0, 0, sprite, 0);
        AnmBuilder_End(enm, script);
    }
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
    CHECK(Result_Log(LaserPool_Register(), LOG_LEVEL_ERROR));
}

static void M_Stop(void)
{
    LaserPool_Remove();
    ItemPool_Remove();
    BulletPool_Remove();
    EnemyPool_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static int32_t M_CountBullets(const BULLET_STATE state)
{
    int32_t count = 0;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        count += g_BulletPool->bullets[i].state == state;
    }
    return count;
}

static int32_t M_CountHarmless(void)
{
    int32_t count = 0;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &g_BulletPool->bullets[i];
        count += bullet->state != BULLET_FREE && bullet->harmless;
    }
    return count;
}

// Updates the ANM list and returns its VM that runs script of the
// enemies' file, or nullptr.
static const ANM_VM *M_FindScript(const int32_t script)
{
    Anm_Update();
    for (int32_t layer = 0; layer < ANM_LAYER_COUNT; layer++) {
        const ANM_VM *vm = Anm_GetLayer(layer);
        for (; vm != nullptr; vm = vm->next_in_layer) {
            if (vm->file == ENEMY_POOL_ANM_SLOT && vm->script_index == script) {
                return vm;
            }
        }
    }
    return nullptr;
}

TEST(function_0_bursts_the_death_effect_and_slows_the_game)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, sub, 2, ECL_OP_CALL_FUNC, 0, 0);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 0.0f, 0.0f);
    M_Start("death", &b);
    // The spawn runs frame 0 and the pool's update frame 1 in the first
    // calc; frame 2 runs in the second.
    Chain_RunCalc();
    CHECK(GameTime_GetSpeed() == 1.0f);
    Chain_RunCalc();
    CHECK(GameTime_GetSpeed() == 0.25f);
    M_Stop();
}

TEST(a_frame_function_runs_each_frame_until_it_is_unset)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_FRAME_FUNC, 0, 0);
    ECL_BUILDER_INSTR(&b, sub, 1, ECL_OP_SET_FRAME_FUNC, 0, -1);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 0.0f, 0.0f);
    M_Start("frame_func", &b);
    // Function 0 quarters the speed before each tick, so the script's
    // clock reaches frame 1 after four runs: the spawn's and the update's
    // in the first calc, one in each of the next two.
    for (int32_t i = 0; i < 3; i++) {
        Chain_RunCalc();
        CHECK(GameTime_GetSpeed() == 0.25f);
        GameTime_Resume();
    }
    Chain_RunCalc();
    CHECK(GameTime_GetSpeed() == 1.0f);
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
    // The call runs in the second calc; the test's bullets are 16 pixels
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

// Aya stands at the origin: the enemy at (10, 20) is 500 squared pixels
// from her, the one at (0, 48) 2304.
TEST(function_6_slows_aya_near_the_enemy)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_CALL_FUNC, 0, 6);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 10.0f, 20.0f);
    EclBuilder_Spawn(&b, 1, sub, 0.0f, 48.0f);
    M_Start("slow_aya", &b);
    CHECK(g_Player->pos.x == 0.0f && g_Player->pos.y == 0.0f);
    Chain_RunCalc();
    CHECK(g_Player->move_scale == 0.25f);
    Chain_RunCalc();
    CHECK(g_Player->move_scale == 0.5625f);
    M_Stop();
}

TEST(functions_15_and_16_mute_the_photo_sounds_and_turn_them_on)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_CALL_FUNC, 0, 15);
    ECL_BUILDER_INSTR(&b, sub, 5, ECL_OP_CALL_FUNC, 0, 16);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 10.0f, 20.0f);
    M_Start("mute", &b);
    CHECK(!g_Session->sounds_muted);
    Chain_RunCalc();
    CHECK(g_Session->sounds_muted);
    for (int32_t i = 0; i < 6; i++) {
        Chain_RunCalc();
    }
    CHECK(!g_Session->sounds_muted);
    M_Stop();
}

TEST(function_7_puts_effects_0_and_1_ahead_of_the_enemy)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SPAWN_HELD_EFFECT, 0, 0, 0);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SPAWN_HELD_EFFECT, 0, 1, 1);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_CALL_FUNC, 0, 7);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 10.0f, 20.0f);
    M_Start("place_markers", &b);
    Chain_RunCalc();
    // At angle 0: 24 pixels right of the enemy, in screen space less the
    // play area's corner.
    for (int32_t i = 0; i < 2; i++) {
        const ANM_VM *const vm = Anm_Find(g_EnemyPool->enemies[0].effects[i]);
        CHECK(vm != nullptr);
        CHECK(vm->pos_offset.x == 226.0f);
        CHECK(vm->pos_offset.y == 20.0f);
        CHECK(vm->rotation.z == 0.0f);
    }
    M_Stop();
}

TEST(function_8_spawns_extra_int_2_s_script_at_the_enemy)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_SET_INT, 1, ECL_VAR_EXTRA_INT_0 + 2, 1);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_CALL_FUNC, 0, 8);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 10.0f, 20.0f);
    M_Start("copy_sprite", &b);
    Chain_RunCalc();
    const ANM_VM *const vm = M_FindScript(1);
    CHECK(vm != nullptr);
    CHECK(vm->pos_offset.x == 330.0f);
    CHECK(vm->pos_offset.y == 36.0f);
    M_Stop();
}

TEST(function_11_sets_the_speed_to_float_7)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    const uint32_t f7 = EclBuilder_Float((float)(ECL_VAR_FLOAT_0 + 7));
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_SET_FLOAT, 1, f7, EclBuilder_Float(0.5f));
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_CALL_FUNC, 0, 11);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 0.0f, 0.0f);
    M_Start("set_speed", &b);
    Chain_RunCalc();
    CHECK(GameTime_GetSpeed() == 0.5f);
    M_Stop();
}

TEST(function_13_restores_the_speed)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    const uint32_t f7 = EclBuilder_Float((float)(ECL_VAR_FLOAT_0 + 7));
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_SET_FLOAT, 1, f7, EclBuilder_Float(0.5f));
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_CALL_FUNC, 0, 11);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_CALL_FUNC, 0, 13);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 0.0f, 0.0f);
    M_Start("restore_speed", &b);
    Chain_RunCalc();
    CHECK(GameTime_GetSpeed() == 1.0f);
    M_Stop();
}

TEST(functions_10_14_and_17_fire_beams_that_hold_40_300_and_120_frames)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    const float extra = (float)ECL_VAR_EXTRA_FLOAT_0;
    const uint32_t angle = EclBuilder_Float(extra + 2.0f);
    const uint32_t length = EclBuilder_Float(extra + 3.0f);
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_SET_FLOAT, 1, angle, EclBuilder_Float(1.0f));
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_SET_FLOAT, 1, length, EclBuilder_Float(100.0f));
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_SET_INT, 1, ECL_VAR_EXTRA_INT_0 + 2, 1);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_CALL_FUNC, 0, 10);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_CALL_FUNC, 0, 14);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_CALL_FUNC, 0, 17);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 10.0f, 20.0f);
    M_Start("beams", &b);
    Chain_RunCalc();
    CHECK_EQ_INT(g_LaserPool->count, 3);
    const int32_t holds[3] = { 40, 300, 120 };
    const LASER *laser = g_LaserPool->first;
    for (int32_t i = 0; i < 3 && laser != nullptr; i++, laser = laser->next) {
        CHECK(laser->spawn.kind == LASER_BEAM);
        CHECK(laser->spawn.pos.x == 10.0f && laser->spawn.pos.y == 20.0f);
        CHECK(laser->spawn.angle == 1.0f);
        CHECK(laser->spawn.max_length == 100.0f);
        CHECK(laser->spawn.width == 16.0f);
        CHECK_EQ_INT(laser->spawn.hold_frames, holds[i]);
        CHECK_EQ_INT(laser->sprite.file, ENEMY_POOL_ANM_SLOT);
        CHECK_EQ_INT(laser->sprite.script_index, 1);
    }
    M_Stop();
}

// The ring's two untagged bullets match extra_ints[2], 0.
TEST(functions_2_and_3_redirect_the_tagged_bullets_and_restore_them)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    const uint32_t speed =
        EclBuilder_Float((float)ECL_VAR_EXTRA_FLOAT_0 + 3.0f);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_FIRE_RING, 0, 0, 2, 1, 0, 0, 0, 0, 0);
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_SET_INT, 1, ECL_VAR_EXTRA_INT_0 + 2, 0);
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_SET_FLOAT, 1, speed, EclBuilder_Float(3.0f));
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_CALL_FUNC, 0, 2);
    ECL_BUILDER_INSTR(&b, sub, 2, ECL_OP_CALL_FUNC, 0, 3);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 10.0f, 20.0f);
    M_Start("redirect", &b);
    Chain_RunCalc();
    int32_t redirected = 0;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &g_BulletPool->bullets[i];
        redirected += bullet->state != BULLET_FREE && bullet->harmless
            && bullet->unphotographed && bullet->velocity.x == 3.0f;
    }
    CHECK_EQ_INT(redirected, 2);
    Chain_RunCalc();
    CHECK_EQ_INT(M_CountHarmless(), 0);
    M_Stop();
}

TEST(function_4_stops_clearing_the_screen)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_CALL_FUNC, 0, 4);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 10.0f, 20.0f);
    M_Start("turn", &b);
    Render_SetClearColor(COLOR_ARGB(0xff, 0x10, 0x20, 0x30));
    Chain_RunCalc();
    CHECK_EQ_INT((int32_t)Render_GetClearColor(), 0);
    M_Stop();
}

TEST(functions_18_and_19_start_and_end_a_photo_transition_at_full_speed)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    const uint32_t f7 = EclBuilder_Float((float)(ECL_VAR_FLOAT_0 + 7));
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_SET_FLOAT, 1, f7, EclBuilder_Float(0.5f));
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_CALL_FUNC, 0, 11);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_CALL_FUNC, 0, 18);
    ECL_BUILDER_INSTR(&b, sub, 2, ECL_OP_CALL_FUNC, 0, 19);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 0.0f, 0.0f);
    M_Start("photo_transition", &b);
    Chain_RunCalc();
    CHECK(Anm_IsPhotoTransition());
    CHECK(GameTime_GetSpeed() == 1.0f);
    Chain_RunCalc();
    CHECK(!Anm_IsPhotoTransition());
    M_Stop();
}

// Extra int 2 counts the transition's frames down; at 60 left it ends.
TEST(function_20_ends_its_photo_transition_with_60_frames_left)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_SET_INT, 1, ECL_VAR_EXTRA_INT_0 + 2, 61);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_FRAME_FUNC, 0, 20);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 0.0f, 0.0f);
    M_Start("photo_transition_frames", &b);
    Stage_SetPhotoTransition(true);
    Chain_RunCalc();
    CHECK(!Anm_IsPhotoTransition());
    M_Stop();
}

TEST(function_21_sends_the_tagged_bullets_at_speed_4_5)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_FIRE_RING, 0, 0, 2, 1, 0, 0, 0, 0, 0);
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_SET_INT, 1, ECL_VAR_EXTRA_INT_0 + 2, 0);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_CALL_FUNC, 0, 21);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 10.0f, 20.0f);
    M_Start("reset_bullets", &b);
    Chain_RunCalc();
    int32_t reset = 0;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &g_BulletPool->bullets[i];
        reset += bullet->state != BULLET_FREE && bullet->speed == 4.5f
            && bullet->running == 0;
    }
    CHECK_EQ_INT(reset, 2);
    M_Stop();
}
