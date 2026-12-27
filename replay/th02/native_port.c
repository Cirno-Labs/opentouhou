#include "replay/harness/native.h"
#include "replay/harness/state.h"
#include "replay/th02/gameplay_sample.h"
#include "replay/th02/harness.h"
#include "replay/th02/start.h"
#include "th02/boss.h"
#include "th02/display/video.h"
#include "th02/program.h"
#include "th02/session.h"
#include "th02/settings.h"
#include "th02/wait.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "pc98/zun/menu.h"

#include <string.h>

typedef struct {
    DRIVER *driver;
    uint32_t buttons;
    bool started;
    ARRAY(INPUT_TIME_SAMPLE) clocks;
} TH02_NATIVE;

static bool M_Idle(void *context)
{
    return Scene_IsOpen(SCENE_TITLE) && g_Menu->page == MENU_PAGE_MAIN
        && !g_Menu->suspended;
}

static void M_Seed(void *context)
{
}

static void M_Configure(void *context)
{
    SETTINGS settings = *g_Settings;
    settings.fix_bomb_transition_overread = false;
    settings.fix_bold_text = false;
    Settings_Set(&settings);
}

// Supplies the date and clock samples that the game's own input schema
// does not cover, from the driver's script or measurement.
static void M_PrepareInput(
    void *const context, DRIVER *const driver, void *const input)
{
    INPUT_SAMPLE *const raw = input;
    raw->date = Driver_Date(driver, raw->date);
    TH02_NATIVE *const native = context;
    for (size_t i = 0; i < raw->clock_count; i++) {
        Driver_RecordClock(
            driver, raw->clocks[i].key, raw->clocks[i].microseconds);
    }
    size_t count;
    const SCRIPT_CLOCK *const clocks = Driver_Clocks(driver, &count);
    Array_Clear(&native->clocks);
    for (size_t i = 0; i < count; i++) {
        Array_Append(
            &native->clocks,
            ((INPUT_TIME_SAMPLE) {
                .key = clocks[i].key,
                .microseconds = clocks[i].microseconds,
            }));
    }
    raw->clocks = native->clocks.items;
    raw->clock_count = count;
}

static void M_Start(void *const arg, void *const data)
{
    TH02_NATIVE *const native = arg;
    if (native->started) {
        return;
    }
    native->started = true;
    size_t count;
    const START_VALUE *const starts = Driver_Starts(native->driver, &count);
    Th02Start_Apply(starts, count, data);
}

static void M_BossPhase(void *const arg, void *const data)
{
    const TH02_NATIVE *const native = arg;
    const BOSS_PHASE_EVENT *const event = data;
    size_t count;
    const START_VALUE *const starts = Driver_Starts(native->driver, &count);
    Th02Start_ApplyBoss(starts, count, event->damage, event->threshold);
}

static void M_SampleMain(uint32_t *const row)
{
    TH02_GAMEPLAY_SAMPLE sample;
    Th02_SampleGameplay(&sample);
    row[TH02_COLUMN_stage] = g_Session->stage;
    row[TH02_COLUMN_score] = (uint32_t)sample.score;
    row[TH02_COLUMN_score_lives] = (uint32_t)sample.lives;
    row[TH02_COLUMN_score_bombs] = (uint32_t)sample.bombs;
    row[TH02_COLUMN_power] = sample.power;
    row[TH02_COLUMN_rng] = sample.rng;
    row[TH02_COLUMN_rng_cursor] = sample.rng_cursor;
    row[TH02_COLUMN_player_x] = (uint32_t)sample.player_x;
    row[TH02_COLUMN_player_y] = (uint32_t)sample.player_y;
}

static void M_SampleVideo(const bool ending, uint32_t *const row)
{
    const uint8_t *const pages[2] = { g_Video->pages[0], g_Video->pages[1] };
    row[TH02_COLUMN_vram_hash] =
        Th02_HashGraphics(pages, ending ? SIZE_MAX : Th02_LoadedTileSources());
    row[TH02_COLUMN_palette_hash] = State_HashBytes(
        STATE_HASH_INIT, g_Video->palette, sizeof(g_Video->palette));
}

static void M_Sample(void *const context, uint32_t *const row)
{
    const TH02_NATIVE *const native = context;
    memset(row, 0, TH02_COLUMN_COUNT * sizeof(*row));
    row[TH02_COLUMN_font_profile] = TH02_FONT_PROFILE_SHINONOME;
    row[TH02_COLUMN_buttons] = native->buttons;
    const SCENE scene = g_SceneStack->scenes[0];
    if (scene != SCENE_LOGO && scene != SCENE_TITLE
        && scene != SCENE_HIGH_SCORES && scene != SCENE_MUSIC_ROOM) {
        const bool ending = *g_ProgramKind == PROGRAM_ENDING;
        row[TH02_COLUMN_program] = ending ? 4 : 3;
        if (ending) {
            row[TH02_COLUMN_count1] = g_WaitVSync->count1;
            row[TH02_COLUMN_count2] = g_WaitVSync->count2;
        } else {
            M_SampleMain(row);
        }
        M_SampleVideo(ending, row);
        return;
    }
    if (scene == SCENE_LOGO) {
        row[TH02_COLUMN_program] = 1;
        // The logo steps once every two VSyncs, counted from its start.
        row[TH02_COLUMN_logo_frame] = g_WaitVSync->count1 / 2u;
        return;
    }
    const MENU *const menu = g_Menu;
    const MENU_GATE main = menu->page == MENU_PAGE_MAIN
        ? menu->gates[MENU_PAGE_MAIN]
        : (MENU_GATE) {};
    const MENU_GATE options = menu->page == MENU_PAGE_OPTIONS
        ? menu->gates[MENU_PAGE_OPTIONS]
        : (MENU_GATE) {};
    row[TH02_COLUMN_program] = 2;
    row[TH02_COLUMN_count1] = g_WaitVSync->count1;
    row[TH02_COLUMN_count2] = g_WaitVSync->count2;
    row[TH02_COLUMN_frame] = (uint32_t)g_Session->frame;
    row[TH02_COLUMN_selection] = (uint32_t)(int32_t)menu->selection;
    row[TH02_COLUMN_in_options] = menu->page == MENU_PAGE_OPTIONS;
    row[TH02_COLUMN_idle] = menu->idle_frame;
    row[TH02_COLUMN_main_ready] = main.drawn;
    row[TH02_COLUMN_main_input] = main.input_allowed;
    row[TH02_COLUMN_options_ready] = options.drawn;
    row[TH02_COLUMN_options_input] = options.input_allowed;
    row[TH02_COLUMN_difficulty] = (uint32_t)g_Settings->difficulty;
    row[TH02_COLUMN_music] = (uint32_t)g_Settings->music;
    row[TH02_COLUMN_bombs] = (uint32_t)g_Settings->bombs;
    row[TH02_COLUMN_lives] = (uint32_t)g_Settings->lives;
    row[TH02_COLUMN_reduce_effects] = g_Session->reduce_effects;
}

static void M_VSync(void *const arg, void *const data)
{
    const TH02_NATIVE *const native = arg;
    Driver_EndCalc(native->driver);
}

static void M_Hook(void *const context, DRIVER *const driver)
{
    TH02_NATIVE *const native = context;
    native->driver = driver;
    native->buttons = Driver_Buttons(driver, 0);
}

#define M_SAVE(name) name,
static const char *const m_Private[] = { TH02_SAVES(M_SAVE) };
#undef M_SAVE

int main(int argc, char **argv)
{
    TH02_NATIVE native = {};
    Array_Create(&native.clocks, &g_HeapAllocator);
    const NATIVE_PORT port = {
        .port = {
            .game = &g_Th02Harness,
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
        { BOSS_EVENT_PHASE, M_BossPhase, &native },
    };
    if (!Result_Log(
            Hook_SubscribeAll(hooks, ARRAY_SIZE(hooks)), LOG_LEVEL_ERROR)) {
        Array_Free(&native.clocks);
        return 2;
    }
    const int result = Native_Main(&port, argc, argv);
    Hook_Clear();
    Array_Free(&native.clocks);
    return result == 0 && Program_Failed() ? 2 : result;
}
