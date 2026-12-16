#include "replay/harness/native.h"
#include "replay/th07/harness.h"
#include "replay/th07/native_state.h"
#include "th07/anm.h"
#include "th07/game.h"
#include "th07/main.h"
#include "th07/scene.h"
#include "th07/scenes/title.h"
#include "th07/settings.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/utils.h"

// Runs th07 on the native backend as th07native.

static bool M_Idle(void *const context)
{
    return Scene_IsOpen(SCENE_TITLE) && Title_IsIdle();
}

// Turns off the fixes, which retail 1.00b lacks, and music and sound, as
// the th07.cfg that retail_port.c stages does. The rest of that file
// matches the settings' defaults.
static void M_Start(void *const arg, void *const data)
{
    START_STATE *const start = data;
    start->rng_seed = 0;
    start->settings.music = SETTINGS_MUSIC_OFF;
    start->settings.sound = false;
    start->settings.fix_replay_desync = false;
    start->settings.fix_input_lag = false;
}

static bool M_InFrameLoop(void *const context)
{
    return Scene_IsOpen(SCENE_TITLE) && Title_IsSplashing();
}

static void M_CalcEnd(void *const arg, void *const data)
{
    if (Anm_HasScreenCopy()) {
        Native_DrawFrame();
    }
    if (M_InFrameLoop(nullptr)) {
        // The original is still in the calc that adds the title.
        return;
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
            .game = &g_Th07Harness,
            .context = &driver,
            .sample = Th07Native_Sample,
            .idle = M_Idle,
        },
        .game = &g_GameDesc,
        .hook = M_Hook,
        .in_frame_loop = M_InFrameLoop,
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
