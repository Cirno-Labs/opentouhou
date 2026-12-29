#include "th11/game.h"

#include "th11/game_time.h"

#include "core/base/log.h"
#include "core/host.h"
#include "stg/chain.h"

#define M_BUTTONS_PRIORITY 0

static const CHAIN_ORDER m_ChainOrder = {
    .add_ahead = true,
    .added_first = true,
    .next_first = true,
};

static CHAIN_ELEM m_ButtonsElem;

static CHAIN_STATUS M_Buttons(void *const arg)
{
    Buttons_Update();
    return Buttons_IsPressed(BUTTONS_MASK_quit) ? CHAIN_QUIT : CHAIN_CONTINUE;
}

RESULT Game_Init(void)
{
    Chain_Init();
    Chain_SetOrder(&m_ChainOrder);
    GameTime_Resume();
    const BUTTONS_SAMPLE input = {};
    Buttons_Latch(&input);
    Buttons_Update();
    Buttons_Update();
    Buttons_LatchKeyPress(nullptr);
    Buttons_ClearPlay();
    Chain_InitElem(&m_ButtonsElem, M_Buttons, nullptr);
    return Chain_AddCalc(&m_ButtonsElem, M_BUTTONS_PRIORITY);
}

bool Game_Tick(const BUTTONS_SAMPLE *const input)
{
    Buttons_Latch(input);
    INPUT_BINDING key;
    const bool key_pressed = Host_GetKeyPress(&key);
    Buttons_LatchKeyPress(key_pressed ? &key : nullptr);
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
}
