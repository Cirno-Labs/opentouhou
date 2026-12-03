#include "replay/harness/native.h"
#include "replay/th06/harness.h"
#include "replay/th06/native_state.h"
#include "th06/game.h"
#include "th06/main.h"
#include "th06/scene.h"
#include "th06/screens/title.h"

#include "core/base/hook.h"
#include "core/base/log.h"

// Runs th06 on the native backend as th06native.

static bool M_Idle(void *const context)
{
    return Scene_Get() == SCENE_TITLE && Title_IsIdle();
}

static void M_Start(void *const arg, void *const data)
{
    START_STATE *const start = data;
    start->rng_seed = 0;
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
            .game = &g_Th06Harness,
            .context = &driver,
            .sample = Th06Native_Sample,
            .idle = M_Idle,
        },
        .game = &g_GameDesc,
        .hook = M_Hook,
    };
    if (!Result_Log(
            Hook_Subscribe(GAME_EVENT_START, M_Start, nullptr), LOG_LEVEL_ERROR)
        || !Result_Log(
            Hook_Subscribe(CHAIN_EVENT_CALC_END, M_CalcEnd, &driver),
            LOG_LEVEL_ERROR)) {
        return 2;
    }
    const int result = Native_Main(&port, argc, argv);
    Hook_Clear();
    return result;
}
