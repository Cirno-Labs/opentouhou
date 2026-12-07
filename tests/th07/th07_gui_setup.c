#include "tests/th07/th07_gui_setup.h"

#include "tests/gfx_recorder.h"
#include "tests/test_dir.h"
#include "tests/th07/fakes/fake.h"
#include "tests/th07/th07_anm_builder.h"
#include "tests/th07/th07_data.h"
#include "th07/anm.h"
#include "th07/bullet_pool.h"
#include "th07/buttons.h"
#include "th07/data.h"
#include "th07/game_time.h"
#include "th07/gui.h"
#include "th07/playfield.h"
#include "th07/progress.h"
#include "th07/session.h"
#include "th07/sound.h"
#include "th07/stage.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "stg/chain.h"

#include <SDL3/SDL.h>
#include <string.h>

#define M_SPRITE_OP 3
#define M_STOP_OP 20
#define M_LABEL_OP 21

static const TH07_DATA_FILE m_Version = { "th07_0100b.ver", "0100b" };
static char *m_Directory;
static GUI_RESULT m_Result;

static void M_ClearCalls(void)
{
    fake_Bullet.clear_to_items_count = 0;
    fake_Enemy.clear_count = 0;
    fake_Enemy.clear_max_bonus = 0;
    fake_Enemy.clear_start = 0;
    fake_Item.collect_all_count = 0;
    fake_Player.border_ends = 0;
    fake_Replay.resave_count = 0;
    memset(&fake_ScreenEffect, 0, sizeof(fake_ScreenEffect));
    fake_Scene.request_count = 0;
    fake_Scene.last_request = (SCENE_EVENT)-1;
    memset(&m_Result, 0, sizeof(m_Result));
}

ANM_BUILDER_ANM *GuiSetup_AddAnm(ANM_BUILDER *const builder)
{
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(builder, 512, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 16.0f, 16.0f);
    AnmBuilder_AddSprite(anm, 1, 16.0f, 0.0f, 16.0f, 16.0f);
    AnmBuilder_AddSprite(anm, 2, 0.0f, 16.0f, 200.0f, 16.0f);
    AnmBuilder_AddSprite(anm, 3, 0.0f, 32.0f, 300.0f, 16.0f);
    AnmBuilder_AddSprite(anm, 4, 32.0f, 0.0f, 16.0f, 16.0f);
    AnmBuilder_AddSprite(anm, 5, 48.0f, 0.0f, 16.0f, 16.0f);
    return anm;
}

void GuiSetup_AddScript(ANM_BUILDER_ANM *const anm, const int32_t id)
{
    const int32_t script = AnmBuilder_BeginScript(anm, id);
    const uint32_t first = 0;
    const uint32_t second = 1;
    const uint32_t label = GUI_SETUP_LABEL;
    AnmBuilder_Instr(anm, script, M_SPRITE_OP, 0, 0, &first, 1);
    AnmBuilder_Instr(anm, script, M_STOP_OP, 0, 0, nullptr, 0);
    AnmBuilder_Instr(anm, script, M_LABEL_OP, 0, 0, &label, 1);
    AnmBuilder_Instr(anm, script, M_SPRITE_OP, 0, 0, &second, 1);
    AnmBuilder_Instr(anm, script, M_STOP_OP, 0, 0, nullptr, 0);
    AnmBuilder_End(anm, script);
}

void GuiSetup_WriteBuilder(
    const ANM_BUILDER *const builder, const char *const name)
{
    AnmBuilder_WriteFile(builder, m_Directory, name);
}

void GuiSetup_WriteAnm(
    const char *const name, const int32_t *const scripts, const int32_t count)
{
    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = GuiSetup_AddAnm(&builder);
    for (int32_t i = 0; i < count; i++) {
        GuiSetup_AddScript(anm, scripts[i]);
    }
    GuiSetup_WriteBuilder(&builder, name);
}

void GuiSetup_WriteStage(const int32_t stage, const MSG_BUILDER *const msg)
{
    char *const face = Str_Format("data/face_%02d_00.anm", stage);
    GuiSetup_WriteAnm(face, nullptr, 0);
    Mem_Free(face);
    // The titles from 0x800, and the song titles at 0x804 and 0x805.
    const int32_t titles[] = { 0, 1, 2, 3, 4, 5 };
    char *const text = Str_Format("data/std%dtxt.anm", stage);
    GuiSetup_WriteAnm(text, titles, 6);
    Mem_Free(text);
    static uint8_t bytes[MSG_BUILDER_MAX_SIZE];
    const size_t size = MsgBuilder_Build(msg, bytes);
    char *const name = Str_Format("data/msg%d.dat", stage);
    Th07Data_WriteFile(m_Directory, name, bytes, size);
    Mem_Free(name);
}

const char *GuiSetup_WriteData(
    const char *const case_name, const int32_t stage,
    const MSG_BUILDER *const msg)
{
    m_Directory = TestDir_Prepare(case_name);
    Th07Data_WriteArchive(m_Directory, &m_Version, 1);
    Th07Data_WriteMusic(m_Directory, nullptr, 0);
    char *const data = Str_Format("%s/data", m_Directory);
    ASSERT(SDL_CreateDirectory(data));
    Mem_Free(data);
    // The lines and the nameplates, from 0x700.
    const int32_t front[] = { 0x100, 0x101, 0x102, 0x103 };
    GuiSetup_WriteAnm("data/front.anm", front, 4);
    // The icon at 0x61e and the snapshot at 0x725.
    const int32_t loading[] = { 0, 0x107 };
    GuiSetup_WriteAnm("data/loading.anm", loading, 2);
    // The player's portrait at 0x4a0 and the boss's at 0x4a2.
    const int32_t face[] = { 0, 2 };
    GuiSetup_WriteAnm("data/face_rm00.anm", face, 2);
    // Holds the caption of the loading screen, at 0x10c.
    GuiSetup_WriteAnm("data/caption.anm", nullptr, 0);
    GuiSetup_WriteStage(stage, msg);
    return m_Directory;
}

void GuiSetup_Start(const int32_t stage)
{
    GfxRecorder_Start();
    ASSERT(Result_Log(Th07Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    memset(&fake_Bullet, 0, sizeof(fake_Bullet));
    memset(&fake_Enemy, 0, sizeof(fake_Enemy));
    memset(&fake_Item, 0, sizeof(fake_Item));
    memset(&fake_Player, 0, sizeof(fake_Player));
    memset(&fake_Replay, 0, sizeof(fake_Replay));
    memset(&fake_Saves, 0, sizeof(fake_Saves));
    memset(&fake_Scene, 0, sizeof(fake_Scene));
    Session_SetStageCleared(false);
    M_ClearCalls();
    Playfield_Reset();
    Progress_Reset();
    Session_Reset();
    Session_SetStage(stage);
    Session_SetDifficulty(1);
    Buttons_Clear();
    Buttons_ClearPlay();
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    memset(&fake_Stage.state, 0, sizeof(fake_Stage.state));
    memset(&fake_Bullets, 0, sizeof(fake_Bullets));
    memset(&fake_Enemies, 0, sizeof(fake_Enemies));
    fake_Bullets.clear_item = ITEM_STAR;
    GameTime_Resume();
    Sound_Reset();
}

RESULT GuiSetup_SetUpStage(
    const char *const case_name, const int32_t stage,
    const MSG_BUILDER *const msg)
{
    GuiSetup_WriteData(case_name, stage, msg);
    GuiSetup_Start(stage);
    return Gui_Register(GuiSetup_Calc);
}

void GuiSetup_SetUp(
    const char *const case_name, const int32_t stage,
    const MSG_BUILDER *const msg)
{
    ASSERT(Result_Log(
        GuiSetup_SetUpStage(case_name, stage, msg), LOG_LEVEL_ERROR));
}

void GuiSetup_TearDown(void)
{
    Chain_Shutdown();
    // Drops a copy a test left pending; no texture is loaded in slot 4.
    ASSERT(IS_OK(Anm_MakeScreenCopy()));
    Anm_Shutdown();
    Th07Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
    m_Directory = nullptr;
}

CHAIN_STATUS GuiSetup_Calc(void *const arg)
{
    m_Result = Gui_Update();
    return CHAIN_CONTINUE;
}

GUI_RESULT GuiSetup_Result(void)
{
    return m_Result;
}

void GuiSetup_Run(const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
        Chain_RunCalc();
    }
}

void GuiSetup_Press(const uint16_t word)
{
    Buttons_Play(word);
}

void GuiSetup_StartMsg(const int32_t index)
{
    Gui_StartMsg(index);
    M_ClearCalls();
}
