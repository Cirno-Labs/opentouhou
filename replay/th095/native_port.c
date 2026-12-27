#include "replay/harness/native.h"
#include "replay/th095/harness.h"
#include "replay/th095/native_state.h"
#include "th095/game.h"
#include "th095/main.h"
#include "th095/settings.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "stg/chain.h"

// Runs th095 on the native backend as th095native.

// Has no main menu to rest at: the port boots to an empty chain so far.
static bool M_Idle(void *const context)
{
    return false;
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

static void M_CalcEnd(void *const arg, void *const data)
{
    DRIVER *const *const driver = arg;
    Driver_EndCalc(*driver);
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
