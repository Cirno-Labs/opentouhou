#include "th07/game.h"

#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/game_time.h"
#include "th07/game_timer.h"
#include "th07/progress.h"
#include "th07/saves.h"
#include "th07/scene.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "shell/game.h"
#include "stg/note.h"

// Measures the program's run time, stopped at first so that it counts
// from the wall clock's start, which comes as the program starts.
static GAME_TIMER m_AppRunTime;

RESULT Game_Init(void)
{
    Gfx_SetPersistentScreen(true);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    GameTime_Resume();
    MUST(Scene_Register(&g_SceneFlow));
    MUST(Anm_Load(0, "data/text.anm", 0x700));
    return Ascii_Register();
}

void Game_AddRunTime(void)
{
    Progress_AddRunTime(GameTimer_Measure(&m_AppRunTime));
}

CHAIN_RUN Game_Warmup(const BUTTONS_SAMPLE *const input)
{
    if (Scene_Get() != SCENE_NONE) {
        return CHAIN_RUN_CONTINUE;
    }
    Buttons_Latch(input);
    for (int32_t frame = 0; frame < 30; frame++) {
        const CHAIN_RUN run = Chain_RunCalc();
        if (run != CHAIN_RUN_CONTINUE) {
            return run;
        }
    }
    return CHAIN_RUN_CONTINUE;
}

bool Game_Tick(const BUTTONS_SAMPLE *const input)
{
    Buttons_Latch(input);
    float tick_rate;
    if (Shell_GetTickRate(&tick_rate)) {
        Saves_CountFrames(tick_rate);
        Ascii_SetFrameRate(tick_rate);
    }
    Chain_RunDraw();
    Note_Draw();
    const CHAIN_RUN run = Chain_RunCalc();
    Result_Log(Anm_DoPendingCopy(), LOG_LEVEL_WARNING);
    if (run == CHAIN_RUN_RESET) {
        Game_Shutdown();
        return Result_Log(Game_Init(), LOG_LEVEL_ERROR);
    }
    return run != CHAIN_RUN_QUIT;
}

void Game_Shutdown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
}
