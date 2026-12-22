#include "th06/game.h"

#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/game_time.h"
#include "th06/playfield.h"
#include "th06/progress.h"
#include "th06/saves.h"
#include "th06/scene.h"
#include "th06/session.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/host.h"
#include "stg/note.h"

RESULT Game_Init(void)
{
    GameTime_Resume();
    Gfx_SetPersistentScreen(GFX_KEEP_COLOR_AND_DEPTH);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    Buttons_ReadSharedFocus();
    GameTime_Freeze(false);
    Playfield_Reset();
    Progress_Reset();
    Session_Reset();
    MUST(Scene_Register());
    MUST(Anm_Load(0, "data/text.anm", 0x700));
    return Ascii_Register();
}

bool Game_Tick(const BUTTONS_SAMPLE *const input)
{
    Buttons_Latch(input);
    float tick_rate;
    if (Host_GetTickRate(&tick_rate)) {
        Saves_CountFrames(tick_rate);
        Ascii_SetFrameRate(tick_rate);
    }
    Chain_RunDraw();
    Note_Draw();
    const CHAIN_RUN run = Chain_RunCalc();
    GameTime_Resume();
    Result_Log(Anm_MakeScreenCopy(), LOG_LEVEL_WARNING);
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
