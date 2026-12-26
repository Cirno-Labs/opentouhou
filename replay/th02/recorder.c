#include "replay/recorder.h"

#include "replay/th02/harness.h"
#include "replay/th02/start.h"
#include "th02/boss.h"
#include "th02/bullet_pool.h"
#include "th02/input.h"
#include "th02/player.h"
#include "th02/program.h"
#include "th02/score.h"
#include "th02/session.h"
#include "th02/settings.h"
#include "th02/stage.h"

#include "core/base/hook.h"
#include "core/base/utils.h"
#include "core/config.h"
#include "core/host.h"
#include "core/host/sdl/fonts.h"

#include <math.h>

// Records a th02 run as th02record, from boot, and saves it as a case
// script whose start lines are the values that the plan's `set` steps
// give. The expansion `start` walks from the title through the shot
// selection into gameplay.

static const char *const m_Scenes[SCENE_COUNT] = {
    [SCENE_LOGO] = "logo",
    [SCENE_OPENING] = "opening",
    [SCENE_TITLE] = "title",
    [SCENE_GAMEPLAY] = "gameplay",
    [SCENE_HIGH_SCORES] = "high_scores",
    [SCENE_MUSIC_ROOM] = "music_room",
    [SCENE_NAME_ENTRY] = "name_entry",
    [SCENE_ENDING] = "ending",
    [SCENE_PAUSE] = "pause",
    [SCENE_BONUS] = "bonus",
    [SCENE_GAME_OVER] = "game_over",
    [SCENE_OPTIONS] = "options",
    [SCENE_SELECT] = "select",
};

// Gives the rights from the middle choice, Defense, that pick each shot
// type on the shot selection, which wraps from the right to the left.
static const RECORDER_VALUE m_Shots[] = {
    { "mobility", 2 },
    { "defense", 0 },
    { "attack", 1 },
};

static const RECORDER_PARAM m_ShotParams[] = {
    { "shot", m_Shots, ARRAY_SIZE(m_Shots) },
};

static const RECORDER_PARAM m_StartParams[] = { { .name = "shot" } };

// Walks from boot into the first stage as the case scripts do, one
// expansion per menu: `title` takes ok on the title screen and shot on
// the menu's Start, `shot SHOT` picks the shot type and starts, and `start
// SHOT` walks both.
static const RECORDER_EXPANSION m_Expansions[] = {
    {
        .name = "title",
        .body = "wait until frame 700\n"
                "tap ok\n"
                "wait until frame 780\n"
                "tap shot\n",
    },
    RECORDER_EXPANSION_OF(
        "shot", m_ShotParams,
        "wait until frame 1000\n"
        "tap right repeat $shot wait 30\n"
        "tap shot\n"),
    RECORDER_EXPANSION_OF(
        "start", m_StartParams,
        "title\n"
        "shot $shot\n"
        "wait until scene gameplay\n"),
};

static const RECORDER_SESSION *m_Session;
static bool m_Initialized;
static bool m_StartApplied;
static bool m_InGameplay;
static int32_t m_Frame;
static uint8_t m_Misses;
static bool m_DeathCounted;
static bool m_TrackingMisses;
static int32_t m_Setbacks;
static uint8_t m_Stage;

// Returns the start values that the plan's `set` steps gave.
static const START_VALUE *M_GetStarts(size_t *const count)
{
    return RecorderSession_GetStarts(m_Session, count);
}

static void M_OnStart(void *const arg, void *const data)
{
    if (!m_StartApplied) {
        m_StartApplied = true;
        size_t count = 0;
        const START_VALUE *const starts = M_GetStarts(&count);
        Th02Start_Apply(starts, count, data);
    }
}

// Applies the boss start values at each damage reset of a boss.
static void M_OnBoss(void *const arg, void *const data)
{
    const BOSS_PHASE_EVENT *const event = data;
    size_t count = 0;
    const START_VALUE *const starts = M_GetStarts(&count);
    Th02Start_ApplyBoss(starts, count, event->damage, event->threshold);
}

// Sets up the game as the native backend does for a case without the
// bomb profile.
static RESULT M_Load(const RECORDER_SESSION *const session)
{
    m_Session = session;
    MUST(SdlHost_MountBuiltinFiles(Host_GetFiles()));
    MUST(SdlHost_ResetFonts(false));
    Settings_Reset();
    m_StartApplied = false;
    m_InGameplay = false;
    m_Frame = 0;
    m_Setbacks = 0;
    m_Misses = 0;
    m_DeathCounted = false;
    m_TrackingMisses = false;
    Hook_Clear();
    const HOOK_SUBSCRIPTION hooks[] = {
        { PROGRAM_EVENT_START, M_OnStart, nullptr },
        { BOSS_EVENT_PHASE, M_OnBoss, nullptr },
    };
    MUST(Hook_SubscribeAll(hooks, ARRAY_SIZE(hooks)));
    m_Initialized = true;
    return g_GameDesc.init();
}

// Gives the game the clock samples that the native backend's frame clock
// gives it, so that a capture of the saved script plays the same run.
// Counts each life lost in play as a setback and keeps the boss's damage.
// Returns whether gameplay runs a stage, its bonus or its leave wipe.
static bool M_IsPlaying(void)
{
    return Scene_IsOpen(SCENE_GAMEPLAY) && !Scene_IsOpen(SCENE_GAME_OVER);
}

static bool M_Tick(const void *const input)
{
    INPUT_SAMPLE raw = *(const INPUT_SAMPLE *)input;
    const uint64_t frame = (uint64_t)ceil(m_Frame * 1000.0 / 60.0) * 1000;
    const INPUT_TIME_SAMPLE clocks[] = {
        { .key = INPUT_TIME_FRAME, .microseconds = frame },
        { .key = INPUT_TIME_ORIGIN, .microseconds = 0 },
        { .key = INPUT_TIME_SCANOUT_KEY, .microseconds = frame },
    };
    raw.clocks = clocks;
    raw.clock_count = sizeof(clocks) / sizeof(clocks[0]);
    m_Frame++;
    const bool running = g_GameDesc.tick(&raw);
    const bool playing = M_IsPlaying();
    if (!m_InGameplay && playing) {
        m_InGameplay = true;
        m_Stage = g_Session->stage;
        m_Misses = g_PlayerMiss->stage_misses;
    }
    if (m_InGameplay && playing) {
        const uint8_t misses = g_PlayerMiss->stage_misses;
        if (!m_TrackingMisses || g_Session->stage != m_Stage
            || misses < m_Misses) {
            m_Misses = misses;
            m_DeathCounted = false;
        }
        const int32_t lost = misses - m_Misses;
        m_Setbacks += MAX(0, lost - (m_DeathCounted ? 1 : 0));
        m_DeathCounted |= lost > 0;
        // Hazards may mark a protected player; Player_Control drops that hit.
        const bool pending = g_Player->hit != 0
            && (g_PlayerMiss->active != 0
                || (g_Player->invincibility == 0
                    && g_Player->bomb_invincible == 0));
        if (pending && !m_DeathCounted) {
            m_Setbacks++;
            m_DeathCounted = true;
        }
        if (g_Player->hit == 0) {
            m_DeathCounted = false;
        }
        m_Misses = misses;
        m_Stage = g_Session->stage;
    } else {
        m_DeathCounted = false;
    }
    m_TrackingMisses = playing;
    return running;
}

static int32_t M_GetSetbacks(void)
{
    return m_Setbacks;
}

// Gives the stage, then the game's own score with the points still
// counting up: a run scores by killing, collecting and getting on through
// the stage, and a dialogue or any wait adds nothing to it.
static RECORDER_SCORE M_GetScore(void)
{
    RECORDER_SCORE score = { .count = 2 };
    if (!m_InGameplay) {
        return score;
    }
    score.values[0] = m_Stage;
    score.values[1] = (int64_t)g_Score->value + g_Score->delta;
    return score;
}

// Ends the run when play ends, as at a game over or the ending.
static bool M_HasEnded(void)
{
    return m_InGameplay && !M_IsPlaying();
}

static RECORDER_STATE M_Sample(void)
{
    return (RECORDER_STATE) {
        .playing = m_InGameplay,
        .ended = M_HasEnded(),
        .setbacks = M_GetSetbacks(),
        .score = M_GetScore(),
    };
}

// Writes the run as a case script.
static RESULT M_Save(
    const char *const path, const void *const inputs, const int32_t frames)
{
    return RecorderGame_SaveCase(m_Session, path, nullptr, inputs, frames);
}

static void M_Unload(void)
{
    if (m_Initialized) {
        g_GameDesc.shutdown();
        m_Initialized = false;
    }
    Hook_Clear();
}

#define M_SAVE(name) name,
static const char *const m_Private[] = { TH02_SAVES(M_SAVE) };
#undef M_SAVE

int main(int argc, char **argv)
{
    const RECORDER_GAME game = {
        .program = "th02record",
        .input_schema = &g_InputSchema,
        .harness = &g_Th02Harness,
        .desc = &g_GameDesc,
        .private_paths = m_Private,
        .private_count = ARRAY_SIZE(m_Private),
        .bot_ini = "replay/th02/bot.ini",
        .max_frames = 400000,
        .scenes = m_Scenes,
        .scene_count = SCENE_COUNT,
        .expansions = m_Expansions,
        .expansion_count = ARRAY_SIZE(m_Expansions),
        .load = M_Load,
        .tick = M_Tick,
        .sample = M_Sample,
        .save = M_Save,
        .unload = M_Unload,
    };
    return Recorder_Main(&game, argc, argv);
}
