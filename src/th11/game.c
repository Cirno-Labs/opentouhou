#include "th11/game.h"

#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/chain.h"
#include "th11/frame_timing.h"
#include "th11/game_time.h"
#include "th11/progress.h"
#include "th11/random.h"
#include "th11/render.h"
#include "th11/replay.h"
#include "th11/scene.h"
#include "th11/scenes/gameplay.h"
#include "th11/scenes/title.h"
#include "th11/screen_effect.h"
#include "th11/session.h"
#include "th11/sound.h"
#include "th11/spell_card.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/host.h"

#define M_BUTTONS_PRIORITY 0

static CHAIN_ELEM m_ButtonsElem;

static CHAIN_STATUS M_Buttons(void *const arg)
{
    Buttons_Update();
    return Buttons_IsPressed(BUTTONS_MASK_quit) && !Scene_IsOpen(SCENE_GAMEPLAY)
        ? CHAIN_QUIT
        : CHAIN_CONTINUE;
}

RESULT Game_Init(void)
{
    FrameTiming_Reset();
    Session_Reset();
    Gameplay_Reset();
    Sound_Reset();
    Chain_Init();
    ScreenEffect_Freeze(false);
    ScreenEffect_SetGameState(false, false, false);
    GameTime_Resume();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    MUST(Render_Register());
    Anm_ResetText();
    Progress_Reset();
    Progress_Load();
    const BUTTONS_SAMPLE input = {};
    Buttons_Latch(&input);
    Buttons_Update();
    Buttons_Update();
    Buttons_LatchKeyPress(nullptr);
    Buttons_ClearPlay();
    Chain_InitElem(&m_ButtonsElem, M_Buttons, nullptr);
    MUST(Chain_AddCalc(&m_ButtonsElem, M_BUTTONS_PRIORITY));
    return Scene_Register();
}

bool Game_Tick(const BUTTONS_SAMPLE *const input)
{
    FrameTiming_LatchClock(
        input->frame_microseconds, input->origin_microseconds);
    // The original settles the card's time after presenting the last frame,
    // when the frame clock has moved on to this one.
    if (g_SpellCard->registered
        && !Result_Log(
            SpellCard_SettleTime((double)input->frame_microseconds / 1000000.0),
            LOG_LEVEL_ERROR)) {
        return false;
    }
    Buttons_Latch(input);
    INPUT_BINDING key;
    const bool key_pressed = Host_GetKeyPress(&key);
    Buttons_LatchKeyPress(key_pressed ? &key : nullptr);
    Title_Poll();
    Hook_Call(GAME_EVENT_CALC_START, nullptr);
    const CHAIN_RUN run = Chain_RunCalc();
    Hook_Call(GAME_EVENT_CALC_END, nullptr);
    if (run == CHAIN_RUN_RESET) {
        Hook_Call(GAME_EVENT_RESET, nullptr);
        Game_Shutdown();
        const uint16_t seed = (uint16_t)(input->frame_microseconds / 1000);
        Random_RestoreSeed(seed);
        Random_RestoreSeedEffects(seed);
        return Result_Log(Game_Init(), LOG_LEVEL_ERROR);
    }
    if (run == CHAIN_RUN_QUIT) {
        return false;
    }
    float tick_rate;
    if (Host_GetTickRate(&tick_rate)) {
        Ascii_SetFrameRate(tick_rate);
    }
    Chain_RunDraw();
    Result_Log(Anm_FlushScreenCopies(), LOG_LEVEL_WARNING);
    FrameTiming_Update(1);
    return true;
}

void Game_Shutdown(void)
{
    Result_Ignore(FrameTiming_SetGame(nullptr));
    Progress_Save();
    Chain_Shutdown();
    Replay_Discard();
    ScreenEffect_SetGameState(false, false, false);
    Render_Shutdown();
    Anm_Shutdown();
}
