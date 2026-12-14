#include "tests/th09/th09_ecl_setup.h"

#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th09/th09_anm_builder.h"
#include "tests/th09/th09_data.h"
#include "th09/anm.h"
#include "th09/bullet_pool.h"
#include "th09/effect_pool.h"
#include "th09/enemy/ecl/vm.h"
#include "th09/game_time.h"
#include "th09/gui.h"
#include "th09/player.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/base/memory.h"
#include "stg/chain.h"
#include "stg/random.h"

#define M_SPRITE 3
#define M_SPRITE_OP 3
#define M_END_OP -1
#define M_EFFECT_SCRIPTS 0x80
#define M_CHARACTER_COUNT 16

ECL_BUILDER g_EclSetupEnemy;
ECL_BUILDER g_EclSetupCharacter;

static char *m_Directory;
static bool m_Registered;
static uint8_t m_File[ECL_BUILDER_MAX_SIZE];

// Shows M_SPRITE until frame 1000.
static ANM_INSTR m_LongInstrs[] = {
    { .opcode = M_SPRITE_OP, .time = 0, .args = { { .i = M_SPRITE } } },
    { .opcode = M_END_OP, .time = 1000 },
};

static ANM_SCRIPT m_Long = { m_LongInstrs, 2, 0 };

static PLAYER_INPUT M_Control([[maybe_unused]] const SIDE_ID side)
{
    return (PLAYER_INPUT) {};
}

static void M_Reset([[maybe_unused]] const SIDE_ID side)
{
}

static void M_Start(
    [[maybe_unused]] const SIDE_ID side, [[maybe_unused]] const float release)
{
}

static const PLAYER_STRATEGY m_Idle = {
    .init = M_Reset,
    .start = M_Start,
    .reset = M_Reset,
    .control = M_Control,
};

static void M_WriteAnm(void)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 256, 256, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 16.0f, 16.0f);
    AnmBuilder_WriteFile(&builder, m_Directory, "enemy1.anm");
    AnmBuilder_WriteFile(&builder, m_Directory, "etama.anm");
    AnmBuilder_WriteFile(&builder, m_Directory, "pl00.anm");
    Th09Data_WriteSht(m_Directory, "pl00.sht");
}

// Opens the folder again, so that the files read what was written.
static void M_Reopen(void)
{
    Th09Data_Unmount();
    Th09Data_OpenFiles(m_Directory);
}

void EclSetup_Prepare(const char *const case_name)
{
    Playfield_Reset();
    GfxRecorder_Start();
    GameTime_Resume();
    Session_Reset();
    Gui_FreeMsg(); // no dialogue holds the timelines
    m_Directory = TestDir_Prepare(case_name);
    M_WriteAnm();
    Th09Data_OpenFiles(m_Directory);
    Random_Seed(7);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        Session_SetCharacter(side, CHARACTER_REIMU);
    }
    EclBuilder_Init(&g_EclSetupEnemy);
    EclBuilder_Init(&g_EclSetupCharacter);
    m_Registered = false;
}

void EclSetup_WriteFiles(void)
{
    size_t size = EclBuilder_Build(&g_EclSetupEnemy, m_File);
    Th09Data_WriteFile(m_Directory, "enemy.ecl", m_File, size);
    size = EclBuilder_Build(&g_EclSetupCharacter, m_File);
    for (int32_t i = 0; i < M_CHARACTER_COUNT; i++) {
        const char *const path = g_PlayerCharacters[i]->ecl_path;
        Th09Data_WriteFile(m_Directory, path, m_File, size);
    }
    M_Reopen();
}

void EclSetup_WriteCharacter(const int32_t character)
{
    const size_t size = EclBuilder_Build(&g_EclSetupCharacter, m_File);
    const char *const path = g_PlayerCharacters[character]->ecl_path;
    Th09Data_WriteFile(m_Directory, path, m_File, size);
    M_Reopen();
}

void EclSetup_Register(void)
{
    EclSetup_WriteFiles();
    m_Registered = true;
    const ANM_SPRITE sprite = {
        .slot = ANM_SLOT_BULLET,
        .width = 16.0f,
        .height = 16.0f,
        .scale_x = 1.0f,
        .scale_y = 1.0f,
    };
    Anm_SetSpriteEntry(M_SPRITE, &sprite);
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        CHECK(Result_Log(Player_Register(side, &m_Idle), LOG_LEVEL_ERROR));
    }
    for (SIDE_ID side = SIDE_P1; side < SIDE_COUNT; side++) {
        CHECK(Result_Log(EffectPool_Register(side), LOG_LEVEL_ERROR));
    }
    for (int32_t i = 0; i < M_EFFECT_SCRIPTS; i++) {
        Anm_SetScriptEntry(EFFECT_FIRST_SCRIPT + i, &m_Long);
    }
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        CHECK(Result_Log(BulletPool_Register(side), LOG_LEVEL_ERROR));
        CHECK(Result_Log(EnemyPool_Register(side), LOG_LEVEL_ERROR));
    }
    for (int32_t i = 0; i < ECL_SETUP_SCRIPTS; i++) {
        Anm_SetScriptEntry(ENEMY_FIRST_SCRIPT + i, &m_Long);
        Anm_SetScriptEntry(PLAYER_FIRST_SPRITE(SIDE_P2) + i, &m_Long);
    }
}

ENEMY *EclSetup_Spawn(
    const ECL_FILE file, const int32_t sub, const VEC3 pos, const bool mirrored)
{
    return EnemyPool_Spawn(SIDE_P1, file, sub, pos, -1, 0, -1, mirrored);
}

void EclSetup_Frames(ENEMY *const enemy, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        CHECK(EnemyEcl_RunEnemy(enemy) == ECL_RUN_CONTINUE);
    }
}

void EclSetup_Teardown(void)
{
    for (SIDE_ID side = SIDE_P1; m_Registered && side < SIDE_SHARED; side++) {
        EnemyPool_Remove(side);
        BulletPool_Remove(side);
        Player_Remove(side);
    }
    for (SIDE_ID side = SIDE_P1; m_Registered && side < SIDE_COUNT; side++) {
        EffectPool_Remove(side);
    }
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        EnemyEcl_Free(side);
    }
    Chain_Shutdown();
    Anm_Shutdown();
    Th09Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}
