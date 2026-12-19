#include "replay/harness/native.h"
#include "replay/th08/harness.h"
#include "replay/th08/native_state.h"
#include "th08/anm.h"
#include "th08/game.h"
#include "th08/gui.h"
#include "th08/main.h"
#include "th08/scene.h"
#include "th08/scenes/title.h"
#include "th08/settings.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "stg/chain.h"

// Runs th08 on the native backend as th08native.

static bool M_Idle(void *const context)
{
    return Scene_IsOpen(SCENE_TITLE) && Title_IsIdle();
}

static void M_RequestFullRepaint(void *const context)
{
    Gui_RedrawHud((int32_t)g_Th08Harness.draw_frames);
}

// Turns off music and sound, as the th08.cfg that retail_port.c stages
// does. The rest of that file matches the settings' defaults.
static void M_Start(void *const arg, void *const data)
{
    START_STATE *const start = data;
    start->rng_seed = 0;
    start->settings.music = SETTINGS_MUSIC_OFF;
    start->settings.sound = false;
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

static void M_RunSkippedCalcs(void *const context, const uint32_t calcs)
{
    Scene_SetLoadCalcs((int32_t)calcs);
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
            .game = &g_Th08Harness,
            .context = &driver,
            .sample = Th08Native_Sample,
            .idle = M_Idle,
            .request_full_repaint = M_RequestFullRepaint,
            .run_skipped_calcs = M_RunSkippedCalcs,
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
