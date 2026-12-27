#include "replay/harness/native.h"
#include "replay/th095/harness.h"
#include "replay/th095/native_state.h"
#include "th095/anm.h"
#include "th095/ascii.h"
#include "th095/game.h"
#include "th095/main.h"
#include "th095/scenes/title.h"
#include "th095/settings.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "stg/chain.h"
#include "stg/random.h"

// Runs th095 on the native backend as th095native.

// Tells whether the title came up, from the calc in which it started.
static bool m_TitleStarted;

// Rests once the title came up.
static bool M_Idle(void *const context)
{
    return m_TitleStarted;
}

// Sets the RNG to 0 and turns off music and sound, as retail_port.c does
// as the title's load ends and as the th095.cfg that it stages does.
static void M_Start(void *const arg, void *const data)
{
    START_STATE *const start = data;
    start->rng_seed = 0;
    start->settings.music = SETTINGS_MUSIC_OFF;
    start->settings.sound = false;
}

// Starts the rows at the calc in which the title first starts, with both
// RNGs and the ascii frame count at 0, as retail_port.c sets them where the
// title's first load ends. A title after a scene keeps them.
static void M_TitleStart(void *const arg, void *const data)
{
    if (m_TitleStarted) {
        return;
    }
    m_TitleStarted = true;
    Random_Seed(0);
    Anm_EffectRandomSeed(0);
    Ascii_ResetUpdateCount();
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
            .game = &g_Th095Harness,
            .context = &driver,
            .sample = Th095Native_Sample,
            .idle = M_Idle,
        },
        .game = &g_GameDesc,
        .hook = M_Hook,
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
