#include "replay/recorder.h"

#include "replay/th05/harness.h"
#include "th05/boss.h"
#include "th05/gameplay.h"
#include "th05/input.h"
#include "th05/player.h"
#include "th05/program.h"
#include "th05/scene.h"
#include "th05/score.h"
#include "th05/session.h"
#include "th05/settings.h"

#include "core/base/utils.h"
#include "core/host.h"
#include "core/host/sdl/fonts.h"
#include "core/vfs.h"

#include <string.h>

// Records TH05 from clean boot through real menus and saves a pinned-clock
// case script. The recorder observes the game without changing its state.

static const char *const m_Stages[] = {
    "1", "2", "3", "4", "5", "6", "extra",
};

static const char *const m_Scenes[SCENE_COUNT] = {
    [SCENE_OPENING] = "opening",
    [SCENE_SETUP] = "setup",
    [SCENE_LOGO] = "logo",
    [SCENE_TITLE] = "title",
    [SCENE_SELECT] = "select",
    [SCENE_HIGH_SCORES] = "high_scores",
    [SCENE_MUSIC_ROOM] = "music_room",
    [SCENE_GAMEPLAY] = "gameplay",
    [SCENE_PAUSE] = "pause",
    [SCENE_GAME_OVER] = "game_over",
    [SCENE_ENDING] = "ending",
    [SCENE_NAME_ENTRY] = "name_entry",
    [SCENE_CUTSCENE] = "cutscene",
    [SCENE_VERDICT] = "verdict",
    [SCENE_ALL_CAST] = "all_cast",
    [SCENE_STAFF_ROLL] = "staff_roll",
    [SCENE_DIALOGUE] = "dialogue",
};

// Eleven ups choose Extra in the six-entry menu. While Extra is locked,
// the five-entry menu lands on Quit instead of starting a normal run.
static const RECORDER_VALUE m_TitleEntries[] = {
    { "start", 0 },      { "quit", 1 },  { "option", 2 },
    { "music_room", 3 }, { "score", 4 }, { "extra", 11 },
};

static const RECORDER_VALUE m_Columns[] = {
    { "reimu", 0 },
    { "marisa", 1 },
    { "mima", 0 },
    { "yuuka", 1 },
};

static const RECORDER_VALUE m_Rows[] = {
    { "reimu", 0 },
    { "marisa", 0 },
    { "mima", 1 },
    { "yuuka", 1 },
};

static const RECORDER_PARAM m_TitleParams[] = {
    { "entry", m_TitleEntries, ARRAY_SIZE(m_TitleEntries) },
};

static const RECORDER_PARAM m_DifficultyParams[] = {
    {
        "difficulty",
        g_RecorderDifficulties,
        ARRAY_SIZE(g_RecorderDifficulties),
    },
};

static const RECORDER_PARAM m_ColumnParams[] = {
    { "character", m_Columns, ARRAY_SIZE(m_Columns) },
};

static const RECORDER_PARAM m_RowParams[] = {
    { "character", m_Rows, ARRAY_SIZE(m_Rows) },
};

static const RECORDER_PARAM m_CharacterParams[] = {
    { .name = "character" },
};

static const RECORDER_PARAM m_StartParams[] = {
    { .name = "difficulty" },
    { .name = "character" },
};

static const RECORDER_EXPANSION m_Expansions[] = {
    {
        .name = "boot",
        .body = "wait until frame 300\n"
                "tap ok hold 4\n"
                "wait until frame 700\n"
                "tap ok hold 4\n"
                "wait until scene title\n"
                "wait until frame 1400\n",
    },
    RECORDER_EXPANSION_OF(
        "title", m_TitleParams,
        "tap up repeat $entry hold 4 wait 44\n"
        "tap ok hold 4 wait 44\n"),
    RECORDER_EXPANSION_OF(
        "difficulty", m_DifficultyParams,
        "title option\n"
        "tap right repeat $difficulty hold 4 wait 44\n"
        "tap cancel hold 4 wait 44\n"
        "tap down repeat 2 hold 4 wait 44\n"),
    RECORDER_EXPANSION_OF(
        "column", m_ColumnParams,
        "tap right repeat $character hold 4 wait 44\n"),
    RECORDER_EXPANSION_OF(
        "row", m_RowParams, "tap down repeat $character hold 4 wait 44\n"),
    RECORDER_EXPANSION_OF(
        "character", m_CharacterParams,
        "wait until scene select\n"
        "wait 96\n"
        "column $character\n"
        "row $character\n"
        "tap ok hold 4 wait 44\n"),
    RECORDER_EXPANSION_OF(
        "start", m_StartParams,
        "boot\n"
        "difficulty $difficulty\n"
        "title start\n"
        "character $character\n"
        "wait until stage 1\n"),
    // Stop confirming after the prompt, so exhausted credits cannot walk
    // through the score and title menus into a fresh game. The neutral
    // stage wait excludes attract demos and fails at the frame cap.
    {
        .name = "continue",
        .body = "wait until scene game_over\n"
                "wait 400\n"
                "tap ok hold 4 wait 44 repeat 2\n"
                "wait until stage 1\n",
    },
    {
        .name = "give_up",
        .body = "tap cancel until scene name_entry hold 4 wait 44\n",
    },
    {
        .name = "finish",
        .body = "tap shot+ok until scene title hold 4 wait 44\n"
                "wait 90\n",
    },
};

typedef struct {
    STAGE stage;
    uint8_t phase;
    int16_t phase_frame;
    uint32_t frame;
    int64_t phase_changes;
    int64_t frames;
    int64_t damage;
    int32_t hp;
    bool active;
    bool timed;
} M_PROGRESS;

static const RECORDER_SESSION *m_Session;
static bool m_Initialized;
static bool m_HasPlayed;
static bool m_InMain;
static bool m_Cleared;
static int32_t m_Frame;
static int32_t m_Setbacks;
static uint8_t m_Misses;
static bool m_DeathCounted;
static uint8_t m_Continues;
static STAGE m_LastStage;
static int64_t m_Points;
static M_PROGRESS m_Progress;

static RESULT M_Load(const RECORDER_SESSION *const session)
{
    m_Session = session;
    FAIL_IF(
        Vfs_Exists(Host_GetFiles(), "MIKO.CFG")
            || Vfs_Exists(Host_GetFiles(), "GENSOU.SCR"),
        "use a clean read-only data view without MIKO.CFG or GENSOU.SCR; "
        "leave the original files unchanged");
    MUST(SdlHost_MountBuiltinFiles(Host_GetFiles()));
    MUST(SdlHost_ResetFonts(false));
    Settings_Reset();
    SETTINGS settings = *g_Settings;
    settings.fix_bold_text = false;
    Settings_Set(&settings);
    m_HasPlayed = false;
    m_InMain = false;
    m_Cleared = false;
    m_Frame = 0;
    m_Setbacks = 0;
    m_Misses = 0;
    m_DeathCounted = false;
    m_Continues = 0;
    m_LastStage = STAGE_ONE;
    m_Points = 0;
    memset(&m_Progress, 0, sizeof(m_Progress));
    // The game cleans up a failed init itself. Unload must then do nothing.
    const RESULT result = g_GameDesc.init();
    m_Initialized = IS_OK(result);
    return result;
}

static bool M_IsMain(void)
{
    return *g_ProgramKind == PROGRAM_MAIN && g_Gameplay->begun
        && g_Session->demo == 0;
}

static bool M_IsPlaying(void)
{
    return M_IsMain() && g_Gameplay->actors_started && g_Gameplay->frame > 0
        && RecorderGame_GetOpenScene() == SCENE_GAMEPLAY;
}

static int64_t M_ReadPoints(const uint8_t *const digits)
{
    int64_t points = 0;
    for (int32_t i = 7; i >= 1; i--) {
        points = points * 10 + digits[i];
    }
    return points;
}

static bool M_IsTimedPhase(const STAGE stage, const uint8_t phase)
{
    switch (stage) {
    case STAGE_FOUR:
        return g_Boss->survivor == BOSS_SURVIVOR_MAI && phase == 5;
    case STAGE_FIVE:
        return phase == 4 || phase == 7 || phase == 8 || phase == 10;
    case STAGE_SIX:
        return phase == 6 || phase == 7 || phase == 9 || phase == 10
            || phase == 12;
    case STAGE_EXTRA:
        return phase == 17;
    default:
        return false;
    }
}

static void M_Observe(void)
{
    const bool main = M_IsMain();
    if (!main) {
        if (m_InMain) {
            m_Points = M_ReadPoints(g_Session->score);
        }
        m_InMain = false;
        m_Progress.active = false;
        if (m_HasPlayed && *g_ProgramKind == PROGRAM_ENDING
            && (g_Session->end_sequence == END_SEQUENCE_BAD
                || g_Session->end_sequence == END_SEQUENCE_GOOD
                || g_Session->end_sequence == END_SEQUENCE_EXTRA)) {
            m_Cleared = true;
        }
        return;
    }
    const uint8_t phase = Boss_GetPhase();
    // The 16-bit actor frame resets after the session advances its stage.
    // The published draw count is monotonic throughout MAIN, so a reset
    // cannot look like a wrap and add tens of thousands of frames.
    const uint32_t frame = g_Gameplay->total_frames;
    const bool fresh = !m_InMain;
    const bool continued = !fresh && m_Continues != g_Score->digits[0];
    if (fresh || m_Progress.stage != g_Session->stage) {
        memset(&m_Progress, 0, sizeof(m_Progress));
        m_Progress.stage = g_Session->stage;
    }
    if (fresh) {
        m_Cleared = false;
    }
    if (fresh || g_Session->misses < m_Misses) {
        m_Misses = g_Session->misses;
        m_DeathCounted = false;
    }
    const int32_t lost = g_Session->misses - m_Misses;
    m_Setbacks += MAX(0, lost - (m_DeathCounted ? 1 : 0));
    m_DeathCounted |= lost > 0;
    // Unlike TH04, Player_Update drops hits on the last protected tick.
    const bool hit = g_Gameplay->actors_started && g_Player->hit
        && g_Player->invincibility == 0 && g_Session->bombs == 0;
    const bool pending = hit
        || (g_Player->miss_time != 0
            && (g_Player->miss_time <= 32 || g_Session->bombs == 0));
    if (pending && !m_DeathCounted) {
        m_Setbacks++;
        m_DeathCounted = true;
    }
    if (g_Player->miss_time == 0 && !hit) {
        m_DeathCounted = false;
    }
    m_Misses = g_Session->misses;
    m_Continues = g_Score->digits[0];
    m_InMain = true;
    m_LastStage = g_Session->stage;
    m_Points = M_ReadPoints(g_Score->digits);
    m_HasPlayed |= M_IsPlaying();
    if (!g_Gameplay->actors_started
        || RecorderGame_GetOpenScene() == SCENE_GAME_OVER) {
        m_Progress.active = false;
        return;
    }
    const int32_t hp = Boss_GetHp();
    if (m_Progress.active && !continued) {
        if (phase == m_Progress.phase) {
            m_Progress.damage += MAX(0, m_Progress.hp - hp);
        }
        m_Progress.phase_changes += phase != m_Progress.phase;
        m_Progress.frames += (uint32_t)(frame - m_Progress.frame);
    }
    m_Progress.phase = phase;
    m_Progress.hp = hp;
    m_Progress.phase_frame = Boss_GetPhaseFrame();
    m_Progress.timed = M_IsTimedPhase(m_Progress.stage, phase);
    m_Progress.frame = frame;
    m_Progress.active = true;
}

static bool M_Tick(const void *const input)
{
    INPUT_SAMPLE sample = *(const INPUT_SAMPLE *)input;
    sample.frame_microseconds = ((uint64_t)m_Frame * 1000 + 59) / 60 * 1000;
    sample.origin_microseconds = 0;
    sample.scanout_microseconds = sample.frame_microseconds;
    m_Frame++;
    const bool running = g_GameDesc.tick(&sample);
    M_Observe();
    return running;
}

static bool M_HasEnded(void)
{
    return m_HasPlayed
        && (!M_IsMain() || RecorderGame_GetOpenScene() == SCENE_GAME_OVER);
}

static RECORDER_STATE M_Sample(void)
{
    RECORDER_SCORE score = { .count = RECORDER_SCORE_MAX };
    if (m_HasPlayed) {
        score.values[0] = m_LastStage + 1;
        score.values[1] = m_Cleared;
        score.values[4] = m_Points;
        if (!M_HasEnded() || m_Cleared) {
            score.values[2] = m_Progress.phase_changes;
            // These phases can end on their clock, while invulnerable
            // hits and destructible hazards can still award points.
            const bool timed = m_Progress.timed;
            score.values[3] =
                timed ? m_Progress.phase_frame : m_Progress.damage;
            score.values[4] = timed ? m_Progress.damage : m_Points;
            score.values[5] = timed ? m_Points : m_Progress.frames;
        }
    }
    return (RECORDER_STATE) {
        .playing = M_IsPlaying(),
        .stage = g_Session->stage,
        .ended = M_HasEnded(),
        .setbacks = m_Setbacks,
        .score = score,
    };
}

static RESULT M_Save(
    const char *const path, const void *const inputs, const int32_t frames)
{
    FAIL_IF(!m_HasPlayed, "the run never reached gameplay");
    FAIL_IF(
        RecorderSession_GetRunStart(m_Session) != 0,
        "enter at boot before setup and menus to export a case script");
    return RecorderGame_SaveCase(
        m_Session, path, "backend clock pinned\n", inputs, frames);
}

static void M_Unload(void)
{
    if (m_Initialized) {
        g_GameDesc.shutdown();
        m_Initialized = false;
    }
}

int main(int argc, char **argv)
{
    const RECORDER_GAME game = {
        .program = "th05record",
        .input_schema = &g_InputSchema,
        .harness = &g_Th05Harness,
        .desc = &g_GameDesc,
        .bot_ini = "replay/th05/bot.ini",
        .max_frames = 400000,
        .stages = m_Stages,
        .stage_count = ARRAY_SIZE(m_Stages),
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
