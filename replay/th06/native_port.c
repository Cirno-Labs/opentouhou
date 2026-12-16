#include "replay/harness/native.h"
#include "replay/th06/harness.h"
#include "replay/th06/native_state.h"
#include "th06/anm.h"
#include "th06/game.h"
#include "th06/main.h"
#include "th06/scene.h"
#include "th06/scenes/title.h"
#include "th06/session.h"
#include "th06/settings.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/utils.h"

// Runs th06 on the native backend as th06native.

static bool M_Idle(void *const context)
{
    return Scene_IsOpen(SCENE_TITLE) && Title_IsIdle();
}

static void M_Start(void *const arg, void *const data)
{
    START_STATE *const start = data;
    start->rng_seed = 0;
    // Matches the config that the retail backend stages.
    start->settings.lives = 2;
    start->settings.bombs = 3;
    start->settings.difficulty = DIFFICULTY_NORMAL;
    start->settings.music = SETTINGS_MUSIC_OFF;
    start->settings.sound = false;
    start->settings.color = SETTINGS_COLOR_32;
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
            .game = &g_Th06Harness,
            .context = &driver,
            .sample = Th06Native_Sample,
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
