#include "tests/th08/th08_play_setup.h"

#include "tests/host_fake.h"
#include "tests/scene_test.h"
#include "tests/test.h"
#include "tests/th08/fakes/fake.h"
#include "th08/anm.h"
#include "th08/buttons.h"
#include "th08/game_time.h"
#include "th08/playfield.h"
#include "th08/progress.h"
#include "th08/replay.h"
#include "th08/saves.h"
#include "th08/scene.h"
#include "th08/scenes/gameplay.h"
#include "th08/session.h"
#include "th08/settings.h"
#include "th08/sound.h"

#include "core/base/memory.h"
#include "stg/chain.h"

#include <string.h>

static char m_Song[] = "th08_01.mid";

void Th08Play_SetUp(void)
{
    FakeHost_Reset();
    const BUTTONS_SAMPLE none = {};
    for (int32_t device = 0; device < INPUT_DEVICE_COUNT; device++) {
        FakeHost_SetDeviceInput((INPUT_DEVICE)device, &none, sizeof(none));
    }
    memset(&fake_Gui, 0, sizeof(fake_Gui));
    memset(&fake_GuiState, 0, sizeof(fake_GuiState));
    memset(&fake_SpellCard, 0, sizeof(fake_SpellCard));
    memset(&fake_Stage, 0, sizeof(fake_Stage));
    fake_Stage.state.data.song_paths[0] = m_Song;
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    fake_PlayerState.shot_type.bombs = 3.0f;
    Settings_Reset();
    Buttons_Clear();
    Buttons_ClearPlay();
    Sound_Reset();
    GameTime_Resume();
    Playfield_Reset();
    Session_Reset();
    Progress_Reset();
    Gameplay_Reset();
    Replay_Reset();
    Saves_Load();
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    CHECK(Result_Log(Scene_Register(), LOG_LEVEL_ERROR));
    SceneTest_StartAt(&g_SceneFlow, SCENE_GAMEPLAY);
}

void Th08Play_TearDown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
    Saves_Free();
}

void Th08Play_Tick(const uint16_t word)
{
    Sound_Reset();
    const BUTTONS_SAMPLE held = Buttons_DecodeWord(word);
    Buttons_Latch(&held);
    Chain_RunCalc();
}

void Th08Play_Run(const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        Th08Play_Tick(0);
    }
}

void Th08Play_Press(const uint16_t word)
{
    Th08Play_Tick(word);
    Th08Play_Tick(0);
}
