#include "replay/recorder.h"

#include "replay/th01/harness.h"
#include "replay/th01/start.h"
#include "th01/boss.h"
#include "th01/input.h"
#include "th01/program.h"
#include "th01/scene.h"
#include "th01/session.h"
#include "th01/settings.h"
#include "th01/stage.h"
#include "th01/stage_objects.h"
#include "th01/stage_timer.h"

#include "core/base/hook.h"
#include "core/base/utils.h"
#include "core/config.h"
#include "core/host.h"
#include "core/host/sdl/fonts.h"

// Records a th01 run as th01record, from boot, and saves it as a case
// script whose start lines are the values that the plan's `set` steps
// give. The expansion `start` walks from the title into gameplay.

static const char *const m_Scenes[SCENE_COUNT] = {
    [SCENE_LOGO] = "logo",           [SCENE_TITLE] = "title",
    [SCENE_OPTIONS] = "options",     [SCENE_GAMEPLAY] = "gameplay",
    [SCENE_PAUSE] = "pause",         [SCENE_BONUS] = "bonus",
    [SCENE_GAME_OVER] = "game_over", [SCENE_NAME_ENTRY] = "name_entry",
    [SCENE_ENDING] = "ending",       [SCENE_ROUTE_SELECT] = "route_select",
};

// Walks from boot into the first stage, `start`, as the case scripts do:
// shot on the title, shot again to start.
static const RECORDER_EXPANSION m_Expansions[] = {
    {
        .name = "start",
        .body = "wait until frame 760\n"
                "tap shot hold 1\n"
                "wait until frame 1000\n"
                "tap shot\n"
                "wait until scene gameplay\n",
    },
};

static const RECORDER_SESSION *m_Session;
static bool m_Initialized;
static bool m_StartApplied;
static bool m_InGameplay;
static int16_t m_StartStage;
static int32_t m_Lives;
static int32_t m_Setbacks;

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
        Th01Start_Apply(starts, count, data);
    }
}

static void M_OnBoss(void *const arg, void *const data)
{
    size_t count = 0;
    const START_VALUE *const starts = M_GetStarts(&count);
    Th01Start_ApplyBoss(starts, count, data);
}

static void M_OnStageTime(void *const arg, void *const data)
{
    size_t count = 0;
    const START_VALUE *const starts = M_GetStarts(&count);
    Th01Start_ApplyStageTime(starts, count, data);
}

// Sets up the game as the native backend does, without the debouncing fix
// that the original lacks.
static RESULT M_Load(const RECORDER_SESSION *const session)
{
    m_Session = session;
    MUST(SdlHost_MountBuiltinFiles(Host_GetFiles()));
    MUST(SdlHost_ResetFonts(false));
    Settings_Reset();
    SETTINGS settings = *g_Settings;
    settings.fix_debouncing = false;
    Settings_Set(&settings);
    m_StartApplied = false;
    m_InGameplay = false;
    m_Setbacks = 0;
    Hook_Clear();
    const HOOK_SUBSCRIPTION hooks[] = {
        { PROGRAM_EVENT_START, M_OnStart, nullptr },
        { BOSS_EVENT_SETUP, M_OnBoss, nullptr },
        { STAGE_TIMER_EVENT_START, M_OnStageTime, nullptr },
    };
    MUST(Hook_SubscribeAll(hooks, ARRAY_SIZE(hooks)));
    m_Initialized = true;
    return g_GameDesc.init();
}

static bool M_IsPlaying(void)
{
    return Scene_IsOpen(SCENE_GAMEPLAY) && !Scene_IsOpen(SCENE_NAME_ENTRY);
}

// Counts each life lost in gameplay as a setback.
static bool M_Tick(const void *const input)
{
    const bool running = g_GameDesc.tick(input);
    if (!m_InGameplay && M_IsPlaying()) {
        m_InGameplay = true;
        m_StartStage = g_Session->stage_id;
        m_Lives = g_Session->lives;
    }
    if (m_InGameplay) {
        m_Setbacks +=
            g_Session->lives < m_Lives ? m_Lives - g_Session->lives : 0;
        m_Lives = g_Session->lives;
    }
    return running;
}

static int32_t M_GetSetbacks(void)
{
    return m_Setbacks;
}

// Gives the boss's phase and the damage dealt to it while a boss runs, or the
// cards removed otherwise, then the score and the bombs left.
static RECORDER_SCORE M_GetScore(void)
{
    RECORDER_SCORE score = { .count = 4 };
    if (!m_InGameplay) {
        return score;
    }
    if (g_Stage->boss != BOSS_NONE && (*g_Boss) != nullptr) {
        score.values[0] = (*g_Boss)->phase;
        score.values[1] = -(*g_Boss)->hp;
    } else {
        for (int32_t i = 0; i < g_StageObjects->card_count; i++) {
            score.values[0] +=
                g_StageObjects->cards[i].flag == STAGE_CARD_REMOVED;
        }
    }
    score.values[2] = g_Session->score;
    score.values[3] = g_Session->bombs;
    return score;
}

// Ends the run when gameplay ends, as at a game over, or moves on to
// another stage.
static bool M_HasEnded(void)
{
    return m_InGameplay
        && (!M_IsPlaying() || g_Session->stage_id != m_StartStage);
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
static const char *const m_Private[] = { TH01_SAVES(M_SAVE) };
#undef M_SAVE

int main(int argc, char **argv)
{
    const RECORDER_GAME game = {
        .program = "th01record",
        .input_schema = &g_InputSchema,
        .harness = &g_Th01Harness,
        .desc = &g_GameDesc,
        .private_paths = m_Private,
        .private_count = ARRAY_SIZE(m_Private),
        .bot_ini = "replay/th01/bot.ini",
        .max_frames = 20000,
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
