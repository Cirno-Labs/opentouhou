#include "th095/game.h"

#include "th095/anm.h"
#include "th095/ascii.h"
#include "th095/game_time.h"
#include "th095/scene.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "stg/chain.h"

static const CHAIN_ORDER m_ChainOrder = {
    .added_first = true,
};

#define M_ANM_PRIORITY 9

static CHAIN_ELEM m_Elem;
static CHAIN_ELEM m_AnmElem;

static CHAIN_STATUS M_Calc(void *const arg)
{
    Buttons_Update();
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_UpdateAnm(void *const arg)
{
    Anm_Update();
    return CHAIN_CONTINUE;
}

RESULT Game_Init(void)
{
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    Chain_SetOrder(&m_ChainOrder);
    GameTime_Resume();
    Chain_InitElem(&m_Elem, M_Calc, nullptr);
    MUST(Chain_AddCalc(&m_Elem, 0));
    MUST(Scene_Register());
    MUST(Ascii_Register());
    Chain_InitElem(&m_AnmElem, M_UpdateAnm, nullptr);
    return Chain_AddCalc(&m_AnmElem, M_ANM_PRIORITY);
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
    Chain_RunDraw();
    return true;
}

void Game_Shutdown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
}
