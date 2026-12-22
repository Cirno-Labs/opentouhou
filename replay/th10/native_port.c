#include "replay/harness/native.h"
#include "replay/th10/harness.h"
#include "replay/th10/native_state.h"
#include "th10/anm.h"
#include "th10/game.h"
#include "th10/main.h"
#include "th10/scenes/title.h"
#include "th10/settings.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "stg/chain.h"
#include "stg/random.h"

// Runs th10 on the native backend as th10native.

// Tells whether the title came up, from the calc in which it started.
static bool m_TitleStarted;

// Rests once the title came up.
static bool M_Idle(void *const context)
{
    return m_TitleStarted;
}

// Turns off music and sound, as the th10.cfg that retail_port.c stages
// does.
static void M_Start(void *const arg, void *const data)
{
    START_STATE *const start = data;
    start->rng_seed = 0;
    start->settings.music = SETTINGS_MUSIC_OFF;
    start->settings.sound = false;
}

// Ticks the loading screen within the first frame, until the title
// starts, as the original's frames before it end no frame of a case.
static bool M_InFrameLoop(void *const context)
{
    return !m_TitleStarted;
}

// Starts the rows at the calc in which the title starts, and sets both
// RNGs to 0 before it, as retail_port.c does: the calcs of the loading
// screen before it depend on the machine in the original.
static void M_TitleStart(void *const arg, void *const data)
{
    m_TitleStarted = true;
    Random_Seed(0);
    Anm_EffectRandomSeed(0);
}

static void M_CalcEnd(void *const arg, void *const data)
{
    DRIVER *const *const driver = arg;
    if (m_TitleStarted) {
        Driver_EndCalc(*driver);
    } else {
        Driver_SkipCalc(*driver);
    }
}

static void M_Hook(void *const context, DRIVER *const driver)
{
    DRIVER **const hooked = context;
    *hooked = driver;
}

int main(int argc, char **argv)
{
    DRIVER *driver = nullptr;
    const NATIVE_PORT port = {
        .port = {
            .game = &g_Th10Harness,
            .context = &driver,
            .sample = Th10Native_Sample,
            .idle = M_Idle,
        },
        .game = &g_GameDesc,
        .hook = M_Hook,
        .in_frame_loop = M_InFrameLoop,
    };
    const HOOK_SUBSCRIPTION hooks[] = {
        { GAME_EVENT_START, M_Start, nullptr },
        { TITLE_EVENT_START, M_TitleStart, nullptr },
        { CHAIN_EVENT_CALC_END, M_CalcEnd, &driver },
    };
    if (!Result_Log(
            Hook_SubscribeAll(hooks, ARRAY_SIZE(hooks)), LOG_LEVEL_ERROR)) {
        return 2;
    }
    const int result = Native_Main(&port, argc, argv);
    Hook_Clear();
    return result;
}
