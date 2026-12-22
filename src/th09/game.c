#include "th09/game.h"

#include "th09/anm.h"
#include "th09/ascii.h"
#include "th09/game_time.h"
#include "th09/network.h"
#include "th09/playfield.h"
#include "th09/scene.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/host.h"
#include "core/scene.h"
#include "stg/chain.h"
#include "stg/note.h"

#include <string.h>

#define M_TEXT_FIRST_SPRITE 0x700

RESULT Game_Init(void)
{
    Gfx_SetPersistentScreen(GFX_KEEP_COLOR);
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    GameTime_Resume();
    MUST(Scene_Register());
    Playfield_Reset();
    MUST(Anm_Load(ANM_SLOT_TEXT, "text.anm", M_TEXT_FIRST_SPRITE));
    return Ascii_Register();
}

// Runs the network's tick: ends a failed match, and in lockstep replaces
// both players' input with the sides' of this frame. Returns false when
// the frame waits for the other side.
static bool M_StepNetwork(
    const BUTTONS_SAMPLE input[BUTTONS_PLAYER_COUNT],
    BUTTONS_SAMPLE played[BUTTONS_PLAYER_COUNT])
{
    Network_Poll();
    if (Network_HasFailed()) {
        const bool running = Network_IsRunning();
        Network_Close();
        if (running) {
            Scene_Notify(SCENE_EVENT_DONE);
        }
        return true;
    }
    if (!Network_IsRunning()) {
        return true;
    }
    uint16_t local = 0;
    for (int32_t i = 0; i < BUTTONS_PLAYER_COUNT; i++) {
        local |= Buttons_EncodeWord(&input[i]);
    }
    uint16_t words[2] = {};
    if (!Network_Step(local, words)) {
        return false;
    }
    played[SIDE_P1] = Buttons_DecodeWord(words[SIDE_P1]);
    played[SIDE_P2] = Buttons_DecodeWord(words[SIDE_P2]);
    return true;
}

bool Game_Tick(const BUTTONS_SAMPLE input[BUTTONS_PLAYER_COUNT])
{
    BUTTONS_SAMPLE played[BUTTONS_PLAYER_COUNT];
    memcpy(played, input, sizeof(played));
    if (Network_IsOpen() && !M_StepNetwork(input, played)) {
        Chain_RunDraw();
        return true;
    }
    Buttons_Latch(played);
    SceneStrategy_BeginCalc();
    Playfield_SetCamera(SIDE_SHARED);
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
        Ascii_SetFrameRate(tick_rate);
    }
    Chain_RunDraw();
    Note_Draw();
    return true;
}

void Game_Shutdown(void)
{
    Network_Close();
    Chain_Shutdown();
    Anm_Shutdown();
}
