#include "th09/game.h"

#include "th09/anm.h"
#include "th09/ascii.h"
#include "th09/game_time.h"
#include "th09/playfield.h"
#include "th09/scene.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "stg/chain.h"

#define M_TEXT_FIRST_SPRITE 0x700

RESULT Game_Init(void)
{
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    GameTime_Resume();
    MUST(Scene_Register());
    Playfield_Reset();
    MUST(Anm_Load(ANM_SLOT_TEXT, "text.anm", M_TEXT_FIRST_SPRITE));
    return Ascii_Register();
}

bool Game_Tick(const BUTTONS_SAMPLE input[BUTTONS_PLAYER_COUNT])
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
