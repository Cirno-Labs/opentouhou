#include "replay/harness/native.h"
#include "replay/th10/harness.h"
#include "replay/th10/native_state.h"
#include "th10/anm.h"
#include "th10/game.h"
#include "th10/main.h"
#include "th10/replay.h"
#include "th10/scenes/title.h"
#include "th10/settings.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "core/io/reader.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <stdio.h>
#include <string.h>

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

// Starts the rows at the calc in which the title starts, and seeds both
// RNGs before it from the case's [start], 0 by default, as retail_port.c
// does: the calcs of the loading screen before it depend on the machine
// in the original.
static void M_TitleStart(void *const arg, void *const data)
{
    DRIVER *const *const driver = arg;
    m_TitleStarted = true;
    size_t count;
    const START_VALUE *const starts = Driver_Starts(*driver, &count);
    const TH10_START start = Th10_Start(starts, count);
    Random_Seed(start.rng_seed);
    Anm_EffectRandomSeed(start.effect_rng_seed);
}

// Holds the replay whose stage records the run takes, read as the first
// stage starts, or nullptr.
static REPLAY_FILE *m_StageStates;

// Reads the replay that the case's stage_states names among its staged
// files.
static RESULT M_ReadStageStates(const DRIVER *const driver)
{
    size_t count;
    const START_VALUE *const starts = Driver_Starts(driver, &count);
    const TH10_START start = Th10_Start(starts, count);
    char name[32];
    MUST(Th10_StageStatesName(&start, name, sizeof(name)));
    char path[48];
    snprintf(path, sizeof(path), "replay/%s", name);
    const STAGED_FILE *const files = Driver_Staged(driver, &count);
    const STAGED_FILE *file = nullptr;
    for (size_t i = 0; i < count; i++) {
        if (strcmp(files[i].path, path) == 0) {
            file = &files[i];
        }
    }
    FAIL_IF(file == nullptr, "no staged %s for stage_states", path);
    READER reader;
    Reader_OpenBuffer(&reader, file->data, file->size, nullptr);
    const RESULT result = Replay_Load(&reader, &m_StageStates);
    Reader_Close(&reader);
    return result;
}

// Puts the stage records of the case's stage_states replay into the game
// at each stage's first calc, as the original's playback does, while the
// run stays live; does nothing without the start field.
static void M_StageStart(void *const arg, void *const data)
{
    DRIVER *const *const driver = arg;
    size_t count;
    const START_VALUE *const starts = Driver_Starts(*driver, &count);
    if (Th10_Start(starts, count).stage_states == 0) {
        return;
    }
    if (m_StageStates == nullptr
        && !Result_Log(M_ReadStageStates(*driver), LOG_LEVEL_ERROR)) {
        return;
    }
    Replay_PutStage(m_StageStates);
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
        { TITLE_EVENT_START, M_TitleStart, &driver },
        { REPLAY_EVENT_STAGE_START, M_StageStart, &driver },
        { CHAIN_EVENT_CALC_END, M_CalcEnd, &driver },
    };
    if (!Result_Log(
            Hook_SubscribeAll(hooks, ARRAY_SIZE(hooks)), LOG_LEVEL_ERROR)) {
        return 2;
    }
    const int result = Native_Main(&port, argc, argv);
    Hook_Clear();
    if (m_StageStates != nullptr) {
        Replay_Free(m_StageStates);
    }
    return result;
}
