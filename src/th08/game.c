#include "th08/game.h"

#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/game_time.h"
#include "th08/loading.h"
#include "th08/saves.h"
#include "th08/scene.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/host.h"
#include "stg/chain.h"
#include "stg/note.h"

// The calcs that the loading sprites run while the original loads at
// start-up, before the first calc that the cases count. The original's
// count depends on the machine; the replay harness holds it at this one.
#define M_STARTUP_LOAD_CALCS 30000

RESULT Game_Init(void)
{
    Gfx_SetPersistentScreen(GFX_KEEP_COLOR);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    GameTime_Resume();
    MUST(Scene_Register());
    MUST(Anm_Load(0, "text.anm", 0x700));
    MUST(Loading_Register());
    Loading_Start((VEC3) { 500.0f, 440.0f, 0.0f });
    Loading_RunLoadCalcs(M_STARTUP_LOAD_CALCS);
    return Ascii_Register();
}

bool Game_Tick(const BUTTONS_SAMPLE *const input)
{
    Buttons_Latch(input);
    const CHAIN_RUN run = Chain_RunCalc();
    if (run == CHAIN_RUN_RESET) {
        Game_Shutdown();
        return Result_Log(Game_Init(), LOG_LEVEL_ERROR);
    }
    if (run == CHAIN_RUN_QUIT) {
        return false;
    }
    // The original measures in its draw chain, after the frame's calcs, so
    // a replay shows the rate its calcs just read.
    float tick_rate;
    if (Host_GetTickRate(&tick_rate)) {
        Saves_CountFrames(tick_rate);
        Ascii_SetFrameRate(tick_rate);
    }
    Chain_RunDraw();
    Note_Draw();
    Result_Log(Anm_MakeScreenCopy(), LOG_LEVEL_WARNING);
    return true;
}

void Game_Shutdown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
}
