#include "replay/harness/native.h"
#include "replay/th11/harness.h"
#include "replay/th11/native_state.h"
#include "th11/chain.h"
#include "th11/game.h"
#include "th11/main.h"
#include "th11/random.h"
#include "th11/settings.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "core/host.h"

// Runs the current native foundation. There is no native title boundary yet;
// cases end by their explicit frame limit rather than a claimed menu idle.

static const char *const m_Private[] = { "scoreth11.dat", "replay", "hint" };

static bool m_InCalc;

static void M_CalcStart(void *const arg, void *const data)
{
    m_InCalc = true;
}

static void M_CalcStop(void *const arg, void *const data)
{
    m_InCalc = false;
}

static bool M_Idle(void *const context)
{
    return false;
}

static void M_Start(void *const arg, void *const data)
{
    START_STATE *const start = data;
    start->rng_seed = 0;
    start->effect_rng_seed = 0;
    start->settings.music = SETTINGS_MUSIC_OFF;
    start->settings.sound = false;
    start->settings.show_fps = false;
}

static void M_CalcEnd(void *const arg, void *const data)
{
    DRIVER *const *const driver = arg;
    if (m_InCalc && !Driver_Done(*driver)) {
        Driver_EndCalc(*driver);
    }
}

static void M_PrepareInput(
    void *const context, DRIVER *const driver, void *const input)
{
    BUTTONS_SAMPLE *const sample = input;
    // The retail frame clock begins one hour after boot.
    uint64_t time = UINT64_C(3600000000) + Host_GetWallClock() * 1000;
    Driver_RecordClock(driver, TH11_CLOCK_FRAME, time);
    Driver_Clock(driver, TH11_CLOCK_FRAME, &time);
    sample->frame_microseconds = time;
}

static void M_Hook(void *const context, DRIVER *const driver)
{
    DRIVER **const hooked = context;
    if (*hooked == nullptr) {
        size_t count;
        const START_VALUE *const starts = Driver_Starts(driver, &count);
        const TH11_START start = Th11_Start(starts, count);
        Random_Seed(start.rng_seed);
        Random_SeedEffects(start.effect_rng_seed);
    }
    *hooked = driver;
}

int main(int argc, char **argv)
{
    DRIVER *driver = nullptr;
    const NATIVE_PORT port = {
        .port = {
            .game = &g_Th11Harness,
            .context = &driver,
            .sample = Th11Native_Sample,
            .idle = M_Idle,
        },
        .game = &g_GameDesc,
        .private_paths = m_Private,
        .private_count = ARRAY_SIZE(m_Private),
        .prepare_input = M_PrepareInput,
        .hook = M_Hook,
    };
    const HOOK_SUBSCRIPTION hooks[] = {
        { GAME_EVENT_START, M_Start, nullptr },
        { GAME_EVENT_CALC_START, M_CalcStart, nullptr },
        { GAME_EVENT_CALC_END, M_CalcStop, nullptr },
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
