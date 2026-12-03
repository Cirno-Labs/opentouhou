#include "replay/harness/native.h"
#include "replay/th03/harness.h"
#include "th03/program.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/utils.h"

#include <string.h>

typedef struct {
    DRIVER *driver;
    uint32_t buttons;
    uint32_t reference_profile;
} TH03_NATIVE;

static bool M_Idle(void *context)
{
    return false;
}

static void M_Seed(void *context)
{
}

static void M_Configure(void *const context)
{
    g_Settings.fix_debouncing = false;
}

static void M_Start(void *const arg, void *const data)
{
    const TH03_NATIVE *const native = arg;
    SESSION *const session = data;
    size_t count;
    const START_VALUE *const starts = Driver_Starts(native->driver, &count);
    Th03_ApplyStart(starts, count, session);
}

static void M_Sample(void *const context, uint32_t *const row)
{
    const TH03_NATIVE *const native = context;
    PROGRAM_VIEW view;
    Program_GetView(&view);
    memset(row, 0, TH03_COLUMN_COUNT * sizeof(*row));
    row[TH03_COLUMN_buttons] = native->buttons;
    row[TH03_COLUMN_program] = view.program;
    row[TH03_COLUMN_count1] = view.count1;
    row[TH03_COLUMN_count2] = view.count2;
    row[TH03_COLUMN_single] = view.input.single;
    row[TH03_COLUMN_p1_input] = view.input.players[0];
    row[TH03_COLUMN_p2_input] = view.input.players[1];
    row[TH03_COLUMN_seed] = view.seed;
    row[TH03_COLUMN_mode] = view.mode;
    row[TH03_COLUMN_p1_character] = view.paletted[0];
    row[TH03_COLUMN_p2_character] = view.paletted[1];
    row[TH03_COLUMN_rank] = (uint32_t)view.options.rank;
    row[TH03_COLUMN_music] = (uint32_t)view.options.music;
    row[TH03_COLUMN_keys] = (uint32_t)view.options.keys;
    row[TH03_COLUMN_battle_frame] = view.battle.frame;
    row[TH03_COLUMN_result_frame] = view.battle.result_frame;
    row[TH03_COLUMN_random_seed] = view.battle.random_seed;
    row[TH03_COLUMN_random_ring_crc] = view.battle.random_ring_crc;
    row[TH03_COLUMN_random_cursor] = view.battle.random_cursor;
    row[TH03_COLUMN_stage] = view.stage;
    row[TH03_COLUMN_lives] = view.lives;
    row[TH03_COLUMN_credits] = view.credits;
    row[TH03_COLUMN_winner] = view.winner;
    row[TH03_COLUMN_round] = view.battle.round;
    row[TH03_COLUMN_p1_wins] = view.battle.wins[0];
    row[TH03_COLUMN_p1_x] = (uint16_t)view.battle.centers[0].x;
    row[TH03_COLUMN_p1_y] = (uint16_t)view.battle.centers[0].y;
    row[TH03_COLUMN_p1_halfhearts] = (uint8_t)view.battle.players[0].halfhearts;
    row[TH03_COLUMN_p1_gauge_charged] = view.battle.players[0].gauge_charged;
    row[TH03_COLUMN_p1_gauge_available] =
        view.battle.players[0].gauge_available;
    row[TH03_COLUMN_p1_bombs] = view.battle.players[0].bombs;
    row[TH03_COLUMN_p1_hyper] = view.battle.players[0].hyper_active;
    row[TH03_COLUMN_p1_score] = view.battle.scores[0];
    row[TH03_COLUMN_p2_wins] = view.battle.wins[1];
    row[TH03_COLUMN_p2_x] = (uint16_t)view.battle.centers[1].x;
    row[TH03_COLUMN_p2_y] = (uint16_t)view.battle.centers[1].y;
    row[TH03_COLUMN_p2_halfhearts] = (uint8_t)view.battle.players[1].halfhearts;
    row[TH03_COLUMN_p2_gauge_charged] = view.battle.players[1].gauge_charged;
    row[TH03_COLUMN_p2_gauge_available] =
        view.battle.players[1].gauge_available;
    row[TH03_COLUMN_p2_bombs] = view.battle.players[1].bombs;
    row[TH03_COLUMN_p2_hyper] = view.battle.players[1].hyper_active;
    row[TH03_COLUMN_p2_score] = view.battle.scores[1];
    row[TH03_COLUMN_font_profile] = TH03_FONT_PROFILE_SHINONOME;
    row[TH03_COLUMN_reference_profile] = native->reference_profile;
}

static void M_VSync(void *const arg, void *const data)
{
    const TH03_NATIVE *const native = arg;
    Driver_EndCalc(native->driver);
}

static void M_PrepareInput(
    void *const context, DRIVER *const driver, void *const input)
{
    INPUT_SAMPLE *const samples = input;
    samples[0].left |= samples[0].p2_shot;
    samples[0].right |= samples[0].p2_bomb;
    samples[0].p2_shot |= samples[0].left;
    samples[0].p2_bomb |= samples[0].right;
    uint64_t time = Shell_GetWallClock() * 1000;
    Driver_RecordClock(driver, TH03_CLOCK_FRAME, time);
    Driver_Clock(driver, TH03_CLOCK_FRAME, &time);
    samples[0].frame_microseconds = time;
    time = 0;
    Driver_RecordClock(driver, TH03_CLOCK_ORIGIN, time);
    Driver_Clock(driver, TH03_CLOCK_ORIGIN, &time);
    samples[0].origin_microseconds = time;
    Driver_Date(driver, 0);
}

static void M_Hook(void *const context, DRIVER *const driver)
{
    TH03_NATIVE *const native = context;
    native->driver = driver;
    native->buttons = Driver_Buttons(driver, 0);
    size_t count;
    const STAGED_FILE *const files = Driver_Staged(driver, &count);
    native->reference_profile = Th03_ReferenceProfile(files, count);
}

int main(int argc, char **argv)
{
    TH03_NATIVE native = {};
    const NATIVE_PORT port = {
        .port = { .game = &g_Th03Harness,
                  .context = &native,
                  .sample = M_Sample,
                  .idle = M_Idle,
                  .seed = M_Seed },
        .game = &g_GameDesc,
        .configure = M_Configure,
        .prepare_input = M_PrepareInput,
        .hook = M_Hook,
    };
    const HOOK_SUBSCRIPTION hooks[] = {
        { PROGRAM_EVENT_VSYNC, M_VSync, &native },
        { PROGRAM_EVENT_START, M_Start, &native },
    };
    if (!Result_Log(
            Hook_SubscribeAll(hooks, ARRAY_SIZE(hooks)), LOG_LEVEL_ERROR)) {
        return 2;
    }
    const int result = Native_Main(&port, argc, argv);
    Hook_Clear();
    return result;
}
