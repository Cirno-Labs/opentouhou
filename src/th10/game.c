#include "th10/game.h"

#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/game_time.h"
#include "th10/progress.h"
#include "th10/render.h"
#include "th10/scene.h"
#include "th10/scenes/gameplay.h"
#include "th10/scenes/title.h"
#include "th10/session.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/host.h"
#include "stg/chain.h"

#define M_BUTTONS_PRIORITY 0

// Orders the chains as th10's task lists do: an element goes ahead of
// those at its priority, and its added runs before it is linked in.
static const CHAIN_ORDER m_ChainOrder = {
    .add_ahead = true,
    .added_first = true,
    .next_first = true,
};

static CHAIN_ELEM m_ButtonsElem;

static CHAIN_STATUS M_Buttons(void *const arg)
{
    Buttons_Update();
    return CHAIN_CONTINUE;
}

RESULT Game_Init(void)
{
    // Keeps the last tick's screen for Anm_ReadScreenCopy; the draw chain
    // clears it first.
    Gfx_SetPersistentScreen(GFX_KEEP_COLOR);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    Chain_SetOrder(&m_ChainOrder);
    GameTime_Resume();
    Render_Reset();
    Session_Reset();
    Gameplay_Reset();
    Progress_Reset();
    Chain_InitElem(&m_ButtonsElem, M_Buttons, nullptr);
    MUST(Chain_AddCalc(&m_ButtonsElem, M_BUTTONS_PRIORITY));
    MUST(Scene_Register());
    return Render_Register();
}

bool Game_Tick(const BUTTONS_SAMPLE *const input)
{
    Buttons_Latch(input);
    INPUT_BINDING key;
    const bool key_pressed = Host_GetKeyPress(&key);
    Buttons_LatchKeyPress(key_pressed ? &key : nullptr);
    Title_Poll();
    const CHAIN_RUN run = Chain_RunCalc();
    if (run == CHAIN_RUN_RESET) {
        Game_Shutdown();
        return Result_Log(Game_Init(), LOG_LEVEL_ERROR);
    }
    if (run == CHAIN_RUN_QUIT) {
        return false;
    }
    // The original measures in its draw chain, after the frame's calcs.
    float tick_rate;
    if (Host_GetTickRate(&tick_rate)) {
        Ascii_SetFrameRate(tick_rate);
    }
    // A screen copy that the calcs requested holds the last tick's frame.
    Result_Log(Anm_ReadScreenCopy(), LOG_LEVEL_WARNING);
    Result_Log(Anm_MakeScreenCopy(), LOG_LEVEL_WARNING);
    Chain_RunDraw();
    return true;
}

void Game_Shutdown(void)
{
    Progress_Save();
    Chain_Shutdown();
    Anm_Shutdown();
}
