#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/th10_anm_builder.h"
#include "tests/th10/th10_data.h"
#include "th10/anm.h"
#include "th10/bomb.h"
#include "th10/effect_pool.h"
#include "th10/enemy/pool.h"
#include "th10/game_time.h"
#include "th10/session.h"

#include "core/base/memory.h"
#include "stg/chain.h"

#include <string.h>

#define M_SCRIPT_COUNT 0x198
#define M_REIMU_SCRIPT 0x190
#define M_MARISA_SCRIPT 0x197
#define M_PLAYER_POS ((VEC3) {})

static char *m_Directory;

static uint32_t M_F(const float f)
{
    uint32_t u;
    memcpy(&u, &f, sizeof(u));
    return u;
}

// Writes bullet.anm, its scripts spread over the builder's entries: each
// bomb's script sets a y scale of its own, which becomes the bomb's
// radius, and deletes the sprite at a time of its own.
static void M_WriteAnm(void)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *anm = nullptr;
    const uint32_t none[1] = { 0 };
    for (int32_t i = 0; i < M_SCRIPT_COUNT; i++) {
        if (i % ANM_BUILDER_MAX_SCRIPTS == 0) {
            anm = AnmBuilder_Add(&builder, 256, 256, "@");
        }
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        float scale_y = 0.0f;
        int16_t end = 0;
        if (i == M_REIMU_SCRIPT) {
            scale_y = 40.0f;
            end = 30;
        } else if (i == M_MARISA_SCRIPT) {
            scale_y = 60.0f;
            end = 20;
        }
        if (end != 0) {
            const uint32_t scale[2] = { M_F(1.0f), M_F(scale_y) };
            AnmBuilder_Instr(anm, script, 50, 0, 0, scale, 2);
            AnmBuilder_Instr(anm, script, 1, end, 0, none, 0);
        } else {
            AnmBuilder_Instr(anm, script, 2, 0, 0, none, 0);
        }
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(&builder, m_Directory, "bullet.anm");
}

static void M_Setup(const char *const case_name, const int32_t character)
{
    static const TH10_DATA_FILE version = { "th10_0100a.ver", "0100a" };
    m_Directory = TestDir_Prepare(case_name);
    Th10Data_WriteArchive(m_Directory, &version, 1);
    M_WriteAnm();
    CHECK(Result_Log(Th10Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Session_Reset();
    Session_SetCharacter(character);
    Session_StartGame(0, 0);
    CHECK(Result_Log(EffectPool_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Bomb_Register(), LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    Bomb_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th10Data_Unmount();
    Mem_Free(m_Directory);
}

// Runs the calcs of frames, each followed by the update of the sprites.
static void M_Run(const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
        Chain_RunCalc();
        Anm_UpdatePrimary();
    }
}

TEST(reimu_s_bomb_rises_until_its_sprite_ends)
{
    M_Setup("reimu_rises", CHARACTER_REIMU);
    CHECK(Bomb_Start(M_PLAYER_POS).started);
    CHECK(g_Bomb->running);
    CHECK(g_Bomb->radius == 32.0f);
    CHECK_EQ_INT(Anm_Find(g_Bomb->vm)->script_index, M_REIMU_SCRIPT);
    CHECK_EQ_INT(g_Session->rank, -128);
    M_Run(30);
    CHECK(g_Bomb->running);
    CHECK(g_Bomb->pos.y == -30.0f);
    CHECK(g_Bomb->radius == 40.0f);
    CHECK_EQ_INT(g_Bomb->timer.current, 30);
    M_Run(1);
    CHECK(!g_Bomb->running);
    CHECK_EQ_INT(g_Bomb->timer.current, 30);
    M_Teardown();
}

TEST(a_bomb_does_not_start_while_one_runs)
{
    M_Setup("once", CHARACTER_REIMU);
    CHECK(Bomb_Start(M_PLAYER_POS).started);
    M_Run(5);
    CHECK(!Bomb_Start(M_PLAYER_POS).started);
    CHECK_EQ_INT(g_Session->rank, -128);
    M_Run(26);
    CHECK(!g_Bomb->running);
    CHECK(Bomb_Start(M_PLAYER_POS).started);
    CHECK_EQ_INT(g_Session->rank, -256);
    M_Teardown();
}

TEST(marisa_s_bomb_has_its_own_sprite_and_rises_faster)
{
    M_Setup("marisa_rises", CHARACTER_MARISA);
    CHECK(Bomb_Start(M_PLAYER_POS).started);
    CHECK(g_Bomb->strategy == &g_BombMarisa);
    CHECK_EQ_INT(Anm_Find(g_Bomb->vm)->script_index, M_MARISA_SCRIPT);
    M_Run(10);
    CHECK(g_Bomb->pos.y < -12.99f && g_Bomb->pos.y > -13.01f);
    CHECK(g_Bomb->radius == 60.0f);
    M_Run(11);
    CHECK(!g_Bomb->running);
    M_Teardown();
}

TEST(a_bomb_deals_more_with_a_boss_there)
{
    M_Setup("damage", CHARACTER_REIMU);
    const VEC3 near = { 10.0f, 0.0f, 0.0f };
    const VEC3 far = { 100.0f, 0.0f, 0.0f };
    CHECK_EQ_INT(Bomb_CalcDamage(near), 0);
    CHECK(Bomb_Start(M_PLAYER_POS).started);
    CHECK_EQ_INT(Bomb_CalcDamage(near), 5);
    CHECK_EQ_INT(Bomb_CalcDamage(far), 0);
    ENEMY boss = {};
    EnemyPool_AssignBoss(0, &boss);
    CHECK_EQ_INT(Bomb_CalcDamage(near), 38);
    CHECK_EQ_INT(Bomb_CalcDamage(far), 20);
    EnemyPool_AssignBoss(0, nullptr);
    M_Run(31);
    CHECK_EQ_INT(Bomb_CalcDamage(near), 0);
    M_Teardown();
}

TEST(marisa_s_bomb_deals_less_to_a_far_boss)
{
    M_Setup("marisa_damage", CHARACTER_MARISA);
    const VEC3 far = { 100.0f, 0.0f, 0.0f };
    CHECK(Bomb_Start(M_PLAYER_POS).started);
    ENEMY boss = {};
    EnemyPool_AssignBoss(0, &boss);
    CHECK_EQ_INT(Bomb_CalcDamage(far), 16);
    EnemyPool_AssignBoss(0, nullptr);
    M_Teardown();
}
