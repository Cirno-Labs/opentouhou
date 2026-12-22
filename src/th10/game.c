#include "th10/game.h"

#include "th10/anm.h"
#include "th10/game_time.h"
#include "th10/loading.h"
#include "th10/render.h"
#include "th10/scenes/title.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "stg/chain.h"

#define M_BUTTONS_PRIORITY 0
#define M_MAIN_PRIORITY 1

// Orders the chains as th10's task lists do: an element goes ahead of
// those at its priority, and its added runs before it is linked in.
static const CHAIN_ORDER m_ChainOrder = {
    .add_ahead = true,
    .added_first = true,
    .next_first = true,
};

// The program's modes, as the original's main task switches them.
typedef enum {
    M_MODE_BOOT,
    M_MODE_LOADING,
    M_MODE_TITLE,
} M_MODE;

static M_MODE m_Mode;
static CHAIN_ELEM m_ButtonsElem;
static CHAIN_ELEM m_MainElem;

static CHAIN_STATUS M_Buttons(void *const arg)
{
    Buttons_Update();
    return CHAIN_CONTINUE;
}

// Moves to the next mode once the current one asks for it: from boot to
// the loading screen at once, and from there to the title once the loading
// screen's calc ran.
static CHAIN_STATUS M_Main(void *const arg)
{
    switch (m_Mode) {
    case M_MODE_BOOT:
        if (!Result_Log(Loading_Register(), LOG_LEVEL_ERROR)) {
            return CHAIN_QUIT;
        }
        m_Mode = M_MODE_LOADING;
        break;
    case M_MODE_LOADING:
        if (!Loading_IsDone()) {
            break;
        }
        if (!Result_Log(Title_Create(), LOG_LEVEL_ERROR)) {
            return CHAIN_QUIT;
        }
        m_Mode = M_MODE_TITLE;
        break;
    case M_MODE_TITLE:
        break;
    }
    return CHAIN_CONTINUE;
}

RESULT Game_Init(void)
{
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    Chain_SetOrder(&m_ChainOrder);
    GameTime_Resume();
    Render_Reset();
    m_Mode = M_MODE_BOOT;
    Chain_InitElem(&m_ButtonsElem, M_Buttons, nullptr);
    MUST(Chain_AddCalc(&m_ButtonsElem, M_BUTTONS_PRIORITY));
    Chain_InitElem(&m_MainElem, M_Main, nullptr);
    MUST(Chain_AddCalc(&m_MainElem, M_MAIN_PRIORITY));
    return Render_Register();
}

bool Game_Tick(const BUTTONS_SAMPLE *const input)
{
    Buttons_Latch(input);
    Title_Poll();
    const CHAIN_RUN run = Chain_RunCalc();
    if (run == CHAIN_RUN_RESET) {
        Game_Shutdown();
        return Result_Log(Game_Init(), LOG_LEVEL_ERROR);
    }
    if (run == CHAIN_RUN_QUIT) {
        return false;
    }
    Chain_RunDraw();
    return true;
}

void Game_Shutdown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
}
