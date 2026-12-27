#include "replay/harness/native.h"
#include "replay/th03/harness.h"
#include "th03/gameplay.h"
#include "th03/player.h"
#include "th03/program.h"
#include "th03/score.h"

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
    SETTINGS settings = *g_Settings;
    settings.fix_debouncing = false;
    settings.fix_bold_text = false;
    Settings_Set(&settings);
}

static void M_Start(void *const arg, void *const data)
{
    const TH03_NATIVE *const native = arg;
    SESSION *const session = data;
    size_t count;
    const START_VALUE *const starts = Driver_Starts(native->driver, &count);
    Th03_ApplyStart(starts, count, session);
    // The DOSBox reference starts OP without running ZUN -3.
    session->logo_shown = true;
}

static void M_Sample(void *const context, uint32_t *const row)
{
    const TH03_NATIVE *const native = context;
    const SESSION *const session = g_Session;
    memset(row, 0, TH03_COLUMN_COUNT * sizeof(*row));
    row[TH03_COLUMN_buttons] = native->buttons;
    row[TH03_COLUMN_program] = *g_ProgramKind;
    row[TH03_COLUMN_count1] = g_WaitVSync->count1;
    row[TH03_COLUMN_count2] = g_WaitVSync->count2;
    row[TH03_COLUMN_single] = g_InputKept->single;
    row[TH03_COLUMN_p1_input] = g_InputKept->players[0];
    row[TH03_COLUMN_p2_input] = g_InputKept->players[1];
    row[TH03_COLUMN_seed] = session->seed;
    row[TH03_COLUMN_mode] = session->mode;
    row[TH03_COLUMN_p1_character] = session->paletted[0];
    row[TH03_COLUMN_p2_character] = session->paletted[1];
    row[TH03_COLUMN_rank] = (uint32_t)session->options.difficulty;
    row[TH03_COLUMN_music] = (uint32_t)session->options.music;
    row[TH03_COLUMN_keys] = (uint32_t)session->options.keys;
    row[TH03_COLUMN_stage] = session->stage;
    row[TH03_COLUMN_lives] = session->lives;
    row[TH03_COLUMN_credits] = session->credits;
    row[TH03_COLUMN_winner] = session->winner;
    row[TH03_COLUMN_font_profile] = TH03_FONT_PROFILE_SHINONOME;
    row[TH03_COLUMN_reference_profile] = native->reference_profile;
    if (!Scene_IsOpen(SCENE_BATTLE)) {
        return;
    }
    const PLAYER *const p1 = &g_Players->players[0];
    const PLAYER *const p2 = &g_Players->players[1];
    row[TH03_COLUMN_battle_frame] = g_Gameplay->frame;
    row[TH03_COLUMN_result_frame] = g_Gameplay->result_frame;
    row[TH03_COLUMN_random_seed] = g_Random->seed;
    row[TH03_COLUMN_random_ring_crc] =
        Crc32_Compute(g_Random->ring, sizeof(g_Random->ring));
    row[TH03_COLUMN_random_cursor] = g_Random->cursor;
    row[TH03_COLUMN_round] = g_Gameplay->round;
    row[TH03_COLUMN_p1_wins] = g_Gameplay->wins[0];
    row[TH03_COLUMN_p1_x] = (uint16_t)p1->center.x;
    row[TH03_COLUMN_p1_y] = (uint16_t)p1->center.y;
    row[TH03_COLUMN_p1_halfhearts] = (uint8_t)p1->halfhearts;
    row[TH03_COLUMN_p1_gauge_charged] = p1->gauge_charged;
    row[TH03_COLUMN_p1_gauge_available] = p1->gauge_available;
    row[TH03_COLUMN_p1_bombs] = p1->bombs;
    row[TH03_COLUMN_p1_hyper] = p1->hyper_active;
    row[TH03_COLUMN_p1_score] = Score_GetValue(0);
    row[TH03_COLUMN_p2_wins] = g_Gameplay->wins[1];
    row[TH03_COLUMN_p2_x] = (uint16_t)p2->center.x;
    row[TH03_COLUMN_p2_y] = (uint16_t)p2->center.y;
    row[TH03_COLUMN_p2_halfhearts] = (uint8_t)p2->halfhearts;
    row[TH03_COLUMN_p2_gauge_charged] = p2->gauge_charged;
    row[TH03_COLUMN_p2_gauge_available] = p2->gauge_available;
    row[TH03_COLUMN_p2_bombs] = p2->bombs;
    row[TH03_COLUMN_p2_hyper] = p2->hyper_active;
    row[TH03_COLUMN_p2_score] = Score_GetValue(1);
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
    uint64_t time = Host_GetWallClock() * 1000;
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

#define M_SAVE(name) name,
static const char *const m_Private[] = { TH03_SAVES(M_SAVE) };
#undef M_SAVE

int main(int argc, char **argv)
{
    TH03_NATIVE native = {};
    const NATIVE_PORT port = {
        .port = {
            .game = &g_Th03Harness,
            .context = &native,
            .sample = M_Sample,
            .idle = M_Idle,
            .seed = M_Seed,
        },
        .game = &g_GameDesc,
        .private_paths = m_Private,
        .private_count = ARRAY_SIZE(m_Private),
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
