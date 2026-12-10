#include "replay/harness/native.h"
#include "replay/th05/harness.h"
#include "th05/input.h"
#include "th05/program.h"
#include "th05/session.h"
#include "th05/settings.h"
#include "th05/wait.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "core/hash/crc32.h"
#include "core/host.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    DRIVER *driver;
    uint32_t buttons;
} TH05_NATIVE;

static bool M_Idle(void *context)
{
    return false;
}

static void M_Seed(void *context)
{
}

// Turns off the fixes, which the original lacks.
static void M_Configure(void *const context)
{
    SETTINGS settings = *g_Settings;
    settings.fix_bold_text = false;
    Settings_Set(&settings);
}

static void M_Sample(void *const context, uint32_t *const row)
{
    const TH05_NATIVE *const native = context;
    const SESSION *const session = g_Session;
    memset(row, 0, TH05_COLUMN_COUNT * sizeof(*row));
    row[TH05_COLUMN_buttons] = native->buttons;
    row[TH05_COLUMN_program] = *g_ProgramKind;
    row[TH05_COLUMN_count1] = g_WaitVSync->count1;
    row[TH05_COLUMN_count2] = g_WaitVSync->count2;
    row[TH05_COLUMN_actions] = g_Input->actions;
    row[TH05_COLUMN_focus] = g_Input->focus;
    row[TH05_COLUMN_menu_seed] = session->seed;
    row[TH05_COLUMN_random_seed] = g_Random->seed;
    row[TH05_COLUMN_random_ring_crc] =
        Crc32_Compute(g_Random->ring, sizeof(g_Random->ring));
    row[TH05_COLUMN_random_cursor] = g_Random->cursor;
    row[TH05_COLUMN_rank] = (uint32_t)session->options.rank;
    row[TH05_COLUMN_lives] = (uint32_t)session->options.lives;
    row[TH05_COLUMN_bombs] = (uint32_t)session->options.bombs;
    row[TH05_COLUMN_music] = (uint32_t)session->options.bgm;
    row[TH05_COLUMN_effects] = (uint32_t)session->options.sound_effects;
    row[TH05_COLUMN_turbo] = session->options.turbo;
    row[TH05_COLUMN_character] = session->character;
    row[TH05_COLUMN_demo] = session->demo;
    row[TH05_COLUMN_logo_shown] = session->logo_shown;
    row[TH05_COLUMN_score0] = session->score[0];
    row[TH05_COLUMN_score1] = session->score[1];
    row[TH05_COLUMN_score2] = session->score[2];
    row[TH05_COLUMN_score3] = session->score[3];
    row[TH05_COLUMN_score4] = session->score[4];
    row[TH05_COLUMN_score5] = session->score[5];
    row[TH05_COLUMN_score6] = session->score[6];
    row[TH05_COLUMN_score7] = session->score[7];
}

static void M_VSync(void *const arg, void *const data)
{
    const TH05_NATIVE *const native = arg;
    Driver_EndCalc(native->driver);
}

static void M_PrepareInput(
    void *const context, DRIVER *const driver, void *const input)
{
    TH05_NATIVE *const native = context;
    native->buttons = Driver_Buttons(driver, 0);
    INPUT_SAMPLE *const sample = input;
    uint64_t time = Host_GetWallClock() * 1000;
    Driver_RecordClock(driver, TH05_CLOCK_FRAME, time);
    Driver_Clock(driver, TH05_CLOCK_FRAME, &time);
    sample->frame_microseconds = time;
    time = 0;
    Driver_RecordClock(driver, TH05_CLOCK_ORIGIN, time);
    Driver_Clock(driver, TH05_CLOCK_ORIGIN, &time);
    sample->origin_microseconds = time;
    time = sample->frame_microseconds;
    Driver_RecordClock(driver, TH05_CLOCK_SCANOUT, time);
    Driver_Clock(driver, TH05_CLOCK_SCANOUT, &time);
    sample->scanout_microseconds = time;
}

static void M_Hook(void *const context, DRIVER *const driver)
{
    TH05_NATIVE *const native = context;
    native->driver = driver;
}

int main(int argc, char **argv)
{
    TH05_NATIVE native = {};
    const NATIVE_PORT port = {
        .port = {
            .game = &g_Th05Harness,
            .context = &native,
            .sample = M_Sample,
            .idle = M_Idle,
            .seed = M_Seed,
        },
        .game = &g_GameDesc,
        .prepare_input = M_PrepareInput,
        .hook = M_Hook,
        .configure = M_Configure,
    };
    const HOOK_SUBSCRIPTION hooks[] = {
        { PROGRAM_EVENT_VSYNC, M_VSync, &native },
    };
    if (!Result_Log(
            Hook_SubscribeAll(hooks, ARRAY_SIZE(hooks)), LOG_LEVEL_ERROR)) {
        return 2;
    }
    const int result = Native_Main(&port, argc, argv);
    Hook_Clear();
    return result;
}
