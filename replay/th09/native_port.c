#include "replay/harness/native.h"
#include "replay/th09/harness.h"
#include "replay/th09/native_state.h"
#include "th09/anm.h"
#include "th09/game.h"
#include "th09/main.h"
#include "th09/scene.h"
#include "th09/scenes/title.h"
#include "th09/settings.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "stg/chain.h"

// Runs th09 on the native backend as th09native.

static bool M_Idle(void *const context)
{
    return Scene_IsOpen(SCENE_TITLE)
        && (Title_IsIdle() || Scene_IsOpen(SCENE_REPLAYS));
}

// Turns off music and sound, as the th09.cfg that retail_port.c stages
// does.
static void M_Start(void *const arg, void *const data)
{
    START_STATE *const start = data;
    start->rng_seed = 0;
    start->date = 20000101;
    start->settings.music = SETTINGS_MUSIC_OFF;
    start->settings.sound = false;
}

static void M_CalcEnd(void *const arg, void *const data)
{
    if (Anm_HasScreenCopy()) {
        Native_DrawFrame();
    }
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
            .game = &g_Th09Harness,
            .context = &driver,
            .sample = Th09Native_Sample,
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
