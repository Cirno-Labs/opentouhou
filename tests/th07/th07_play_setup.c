#include "tests/th07/th07_play_setup.h"

#include "tests/test_dir.h"
#include "tests/th07/fakes/fake.h"
#include "tests/th07/th07_anm_builder.h"
#include "tests/th07/th07_data.h"
#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/bullet_pool.h"
#include "th07/data.h"
#include "th07/effect_pool.h"
#include "th07/enemy.h"
#include "th07/game_time.h"
#include "th07/gui.h"
#include "th07/item_pool.h"
#include "th07/player.h"
#include "th07/playfield.h"
#include "th07/progress.h"
#include "th07/session.h"
#include "th07/sound.h"
#include "th07/stage.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <SDL3/SDL.h>
#include <string.h>

#define M_SPRITE_OP 3
#define M_DELETE_OP 1

static const TH07_DATA_FILE m_Version = { "th07_0100b.ver", "0100b" };
static char *m_Directory;

static void M_AddScript(
    ANM_BUILDER_ANM *const anm, const int32_t script, const int32_t sprite,
    const int16_t end)
{
    const int32_t index =
        AnmBuilder_BeginScript(anm, script - PLAY_SETUP_SPRITE_8);
    const uint32_t arg = (uint32_t)(sprite - PLAY_SETUP_SPRITE_8);
    AnmBuilder_Instr(anm, index, M_SPRITE_OP, 0, 0, &arg, 1);
    AnmBuilder_Instr(anm, index, M_DELETE_OP, end, 0, nullptr, 0);
    AnmBuilder_End(anm, index);
}

// Writes etama.anm as th07/bullet_pool's test does.
static void M_WriteEtama(void)
{
    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 256, 256, "@");
    for (int32_t i = 0; i < 16; i++) {
        AnmBuilder_AddSprite(anm, i, 0.0f, 0.0f, 8.0f, 8.0f);
        AnmBuilder_AddSprite(anm, 16 + i, 0.0f, 0.0f, 16.0f, 16.0f);
        AnmBuilder_AddSprite(anm, 32 + i, 0.0f, 0.0f, 32.0f, 32.0f);
        AnmBuilder_AddSprite(anm, 48 + i, 0.0f, 0.0f, 64.0f, 64.0f);
    }
    M_AddScript(anm, 512, PLAY_SETUP_SPRITE_8, 1000);
    for (int32_t i = 513; i <= 518; i++) {
        M_AddScript(anm, i, PLAY_SETUP_SPRITE_16, 1000);
    }
    for (int32_t i = 519; i <= 521; i++) {
        M_AddScript(anm, i, PLAY_SETUP_SPRITE_32, 1000);
    }
    M_AddScript(anm, 680, PLAY_SETUP_SPRITE_64, 1000);
    M_AddScript(anm, 527, PLAY_SETUP_SPRITE_8, 4);
    M_AddScript(anm, 528, PLAY_SETUP_SPRITE_16, 4);
    M_AddScript(anm, 529, PLAY_SETUP_SPRITE_32, 4);
    M_AddScript(anm, 681, PLAY_SETUP_SPRITE_64, 4);
    for (int32_t i = 0; i < 3; i++) {
        M_AddScript(anm, 530 + i, PLAY_SETUP_SPRITE_8, (int16_t)(2 + i));
        M_AddScript(anm, 533 + i, PLAY_SETUP_SPRITE_16, (int16_t)(2 + i));
    }
    M_AddScript(anm, 536, PLAY_SETUP_SPRITE_32, 3);
    M_AddScript(anm, 682, PLAY_SETUP_SPRITE_64, 3);
    AnmBuilder_WriteFile(&builder, m_Directory, "data/etama.anm");
}

static void M_WriteOneSprite(const char *const name)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 8.0f, 8.0f);
    AnmBuilder_End(anm, AnmBuilder_BeginScript(anm, 0));
    AnmBuilder_WriteFile(&builder, m_Directory, name);
}

// Runs the bullets and spawns their drops, as the game manager does.
static CHAIN_STATUS M_CalcBullets(void *const arg)
{
    const BULLET_DROPS drops = BulletPool_Update();
    ItemPool_SpawnDrops(drops.drops, drops.count);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_DrawBullets(void *const arg)
{
    BulletPool_DrawLasers();
    BulletPool_DrawBullets();
    return CHAIN_CONTINUE;
}

const char *PlaySetup_SetUp(const char *const case_name, const uint16_t seed)
{
    m_Directory = TestDir_Prepare(case_name);
    Th07Data_WriteArchive(m_Directory, &m_Version, 1);
    Th07Data_WriteMusic(m_Directory, nullptr, 0);
    char *const data = Str_Format("%s/data", m_Directory);
    ASSERT(SDL_CreateDirectory(data));
    Mem_Free(data);
    M_WriteEtama();
    M_WriteOneSprite("data/eff01.anm");
    M_WriteOneSprite("data/stg1enm.anm");
    ASSERT(Result_Log(Th07Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    Random_Seed(seed);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    Playfield_Reset();
    Progress_Reset();
    Session_Reset();
    Session_SetStage(1);
    Session_SetDifficulty(1);
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    memset(&fake_Stage, 0, sizeof(fake_Stage));
    memset(&fake_GuiState, 0, sizeof(fake_GuiState));
    memset(&fake_Ascii, 0, sizeof(fake_Ascii));
    memset(&fake_Gui, 0, sizeof(fake_Gui));
    memset(&fake_Item, 0, sizeof(fake_Item));
    memset(&fake_Player, 0, sizeof(fake_Player));
    memset(&fake_Replay, 0, sizeof(fake_Replay));
    memset(&fake_Saves, 0, sizeof(fake_Saves));
    memset(&fake_Scene, 0, sizeof(fake_Scene));
    memset(&fake_ScreenEffect, 0, sizeof(fake_ScreenEffect));
    fake_Player.hit = PLAYER_CONTACT_NONE;
    fake_Player.graze = PLAYER_CONTACT_NONE;
    Session_SetStageCleared(false);
    GameTime_Resume();
    ASSERT(Result_Log(
        BulletPool_Register(M_CalcBullets, M_DrawBullets), LOG_LEVEL_ERROR));
    ASSERT(Result_Log(EffectPool_Register(), LOG_LEVEL_ERROR));
    ASSERT(Result_Log(EnemyPool_Register(), LOG_LEVEL_ERROR));
    for (int32_t i = 0x2ab; i <= 0x304; i++) {
        Anm_SetScriptEntry(i, Anm_GetScript(0x2dc));
    }
    Sound_Reset();
    return m_Directory;
}

void PlaySetup_TearDown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
    Th07Data_Unmount();
    Mem_Free(m_Directory);
}
