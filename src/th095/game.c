#include "th095/game.h"

#include "th095/anm.h"
#include "th095/ascii.h"
#include "th095/game_time.h"
#include "th095/loading.h"
#include "th095/progress.h"
#include "th095/render.h"
#include "th095/scene.h"
#include "th095/session.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/host.h"
#include "stg/chain.h"

static const CHAIN_ORDER m_ChainOrder = {
    .added_first = true,
};

static CHAIN_ELEM m_Elem;

static CHAIN_STATUS M_Calc(void *const arg)
{
    Buttons_Update();
    return CHAIN_CONTINUE;
}

RESULT Game_Init(void)
{
    Gfx_SetPersistentScreen(GFX_KEEP_COLOR);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    Chain_SetOrder(&m_ChainOrder);
    GameTime_Resume();
    Session_Reset();
    Chain_InitElem(&m_Elem, M_Calc, nullptr);
    MUST(Chain_AddCalc(&m_Elem, 0));
    MUST(Scene_Register());
    Render_Reset();
    MUST(Render_Register());
    return Loading_Register();
}

bool Game_Tick(const BUTTONS_SAMPLE *const input)
{
    Buttons_Latch(input);
    Render_BeginCalc();
    const CHAIN_RUN run = Chain_RunCalc();
    if (run == CHAIN_RUN_RESET) {
        Game_Shutdown();
        return Result_Log(Game_Init(), LOG_LEVEL_ERROR);
    }
    if (run == CHAIN_RUN_QUIT) {
        return false;
    }
    float tick_rate;
    if (Host_GetTickRate(&tick_rate)) {
        Ascii_SetFrameRate(tick_rate);
    }
    Render_BeginDraw();
    Chain_RunDraw();
    // A screen copy requested in this calc copies the screen as drawn.
    Result_Log(Anm_ReadScreenCopy(), LOG_LEVEL_WARNING);
    return true;
}

void Game_Shutdown(void)
{
    Progress_Save();
    Chain_Shutdown();
    Anm_Shutdown();
}
