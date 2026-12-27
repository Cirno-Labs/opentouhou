#include "replay/harness/native.h"
#include "replay/th01/files.h"
#include "replay/th01/harness.h"
#include "replay/th01/native_state.h"
#include "replay/th01/start.h"
#include "th01/boss.h"
#include "th01/program.h"
#include "th01/scene.h"
#include "th01/settings.h"
#include "th01/stage_timer.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "pc98/zun/menu.h"

// Runs th01 on the native backend as th01native.

static bool M_Idle(void *const context)
{
    return Scene_IsOpen(SCENE_TITLE) && !Scene_IsOpen(SCENE_OPTIONS)
        && g_Menu->page == MENU_PAGE_MAIN;
}

// Does nothing: OP's frame_rand starts at 0, and gameplay seeds its RNG
// from it.
static void M_Seed(void *const context)
{
}

// Turns off the fixes, which the original lacks.
static void M_Configure(void *const context)
{
    SETTINGS settings = *g_Settings;
    settings.fix_debouncing = false;
    settings.fix_bold_text = false;
    Settings_Set(&settings);
}

static void M_VSync(void *const arg, void *const data)
{
    const TH01_NATIVE *const native = arg;
    Driver_EndCalc(native->driver);
}

static void M_Start(void *const arg, void *const data)
{
    TH01_NATIVE *const native = arg;
    if (native->started) {
        return;
    }
    native->started = true;
    size_t count;
    const START_VALUE *const starts = Driver_Starts(native->driver, &count);
    Th01Start_Apply(starts, count, data);
}

static void M_Boss(void *const arg, void *const data)
{
    int16_t *const hp = data;
    TH01_NATIVE *const native = arg;
    size_t count;
    const START_VALUE *const starts = Driver_Starts(native->driver, &count);
    Th01Start_ApplyBoss(starts, count, hp);
}

static void M_StageTime(void *const arg, void *const data)
{
    uint16_t *const time = data;
    TH01_NATIVE *const native = arg;
    size_t count;
    const START_VALUE *const starts = Driver_Starts(native->driver, &count);
    Th01Start_ApplyStageTime(starts, count, time);
}

static void M_Hook(void *const context, DRIVER *const driver)
{
    TH01_NATIVE *const native = context;
    native->driver = driver;
    native->buttons = Driver_Buttons(driver, 0);
}

#define M_SAVE(name) name,
static const char *const m_Private[] = { TH01_SAVES(M_SAVE) };
#undef M_SAVE

int main(int argc, char **argv)
{
    TH01_NATIVE native = {};
    const NATIVE_PORT port = {
        .port = {
            .game = &g_Th01Harness,
            .context = &native,
            .sample = Th01Native_Sample,
            .idle = M_Idle,
            .seed = M_Seed,
            .files = g_Th01Files,
            .file_count = ARRAY_SIZE(g_Th01Files),
        },
        .game = &g_GameDesc,
        .private_paths = m_Private,
        .private_count = ARRAY_SIZE(m_Private),
        .configure = M_Configure,
        .hook = M_Hook,
    };
    const HOOK_SUBSCRIPTION hooks[] = {
        { PROGRAM_EVENT_VSYNC, M_VSync, &native },
        { PROGRAM_EVENT_START, M_Start, &native },
        { BOSS_EVENT_SETUP, M_Boss, &native },
        { STAGE_TIMER_EVENT_START, M_StageTime, &native },
    };
    if (!Result_Log(
            Hook_SubscribeAll(hooks, ARRAY_SIZE(hooks)), LOG_LEVEL_ERROR)) {
        return 2;
    }
    const int result = Native_Main(&port, argc, argv);
    Hook_Clear();
    return result;
}
