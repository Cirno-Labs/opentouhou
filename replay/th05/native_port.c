#include "replay/harness/native.h"
#include "replay/th05/harness.h"
#include "th05/bomb.h"
#include "th05/boss.h"
#include "th05/bullet_pool.h"
#include "th05/gameplay.h"
#include "th05/input.h"
#include "th05/item_pool.h"
#include "th05/midboss.h"
#include "th05/player.h"
#include "th05/program.h"
#include "th05/score.h"
#include "th05/session.h"
#include "th05/settings.h"
#include "th05/shot_pool.h"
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
    const GAMEPLAY *const gameplay = g_Gameplay;
    const uint8_t *const score =
        gameplay->begun ? g_Score->digits : session->score;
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
    row[TH05_COLUMN_rank] = (uint32_t)session->options.difficulty;
    row[TH05_COLUMN_lives] = (uint32_t)session->options.lives;
    row[TH05_COLUMN_bombs] = (uint32_t)session->options.bombs;
    row[TH05_COLUMN_music] = (uint32_t)session->options.music;
    row[TH05_COLUMN_effects] = (uint32_t)session->options.sound_effects;
    row[TH05_COLUMN_turbo] = session->options.turbo;
    row[TH05_COLUMN_character] = session->character;
    row[TH05_COLUMN_demo] = session->demo;
    row[TH05_COLUMN_logo_shown] = session->logo_shown;
    row[TH05_COLUMN_stage] = session->stage;
    row[TH05_COLUMN_end_sequence] = session->end_sequence;
    row[TH05_COLUMN_misses] = session->misses;
    row[TH05_COLUMN_bombs_used] = session->bombs_used;
    if (gameplay->begun) {
        const PLAYER *const player = g_Player;
        row[TH05_COLUMN_gameplay_active] = 1;
        row[TH05_COLUMN_frame] = gameplay->frame;
        row[TH05_COLUMN_std_frames] = gameplay->std_frames;
        row[TH05_COLUMN_total_frames] = gameplay->total_frames;
        row[TH05_COLUMN_slow_frames] = gameplay->slow_frames;
        row[TH05_COLUMN_gameplay_rank] = gameplay->rank;
        row[TH05_COLUMN_slowdown] = gameplay->slowdown;
        row[TH05_COLUMN_scroll_active] = gameplay->scroll_active;
        row[TH05_COLUMN_player_x] = (uint16_t)player->position.x;
        row[TH05_COLUMN_player_y] = (uint16_t)player->position.y;
        row[TH05_COLUMN_hit] = player->hit;
        row[TH05_COLUMN_miss_time] = player->miss_time;
        row[TH05_COLUMN_invincibility] = player->invincibility;
        row[TH05_COLUMN_power] = g_ShotPower->power;
        row[TH05_COLUMN_shot_level] = g_ShotPower->level;
        row[TH05_COLUMN_dream] = g_ItemPool->dream;
        row[TH05_COLUMN_run_lives] = session->lives;
        row[TH05_COLUMN_run_bombs] = session->bombs;
        row[TH05_COLUMN_graze] = g_BulletPool->graze;
        row[TH05_COLUMN_boss_phase] =
            gameplay->actors_started ? Boss_GetPhase() : 0;
        row[TH05_COLUMN_midboss_active] =
            gameplay->actors_started && g_Midboss->active;
        row[TH05_COLUMN_bomb_active] = g_Bomb->active;
    }
    row[TH05_COLUMN_score0] = score[0];
    row[TH05_COLUMN_score1] = score[1];
    row[TH05_COLUMN_score2] = score[2];
    row[TH05_COLUMN_score3] = score[3];
    row[TH05_COLUMN_score4] = score[4];
    row[TH05_COLUMN_score5] = score[5];
    row[TH05_COLUMN_score6] = score[6];
    row[TH05_COLUMN_score7] = score[7];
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

#define M_SAVE(name) name,
static const char *const m_Private[] = { TH05_SAVES(M_SAVE) };
#undef M_SAVE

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
        .private_paths = m_Private,
        .private_count = ARRAY_SIZE(m_Private),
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
