#include "replay/recorder.h"

#include "replay/th04/harness.h"
#include "th04/boss.h"
#include "th04/gameplay.h"
#include "th04/player.h"
#include "th04/program.h"
#include "th04/scene.h"
#include "th04/score.h"
#include "th04/session.h"
#include "th04/settings.h"

#include "core/base/utils.h"
#include "core/config.h"
#include "core/host.h"
#include "core/host/sdl/fonts.h"

#include <string.h>

// Records a th04 run as th04record, from boot, and saves it as a case
// script. The expansions walk the menus by keyboard, as a player does.

typedef struct {
    bool active;
    STAGE stage;
    uint8_t phase;
    uint8_t continues;
    uint16_t frame;
    int64_t phase_changes;
    int64_t frames;
    int64_t phase_frames;
    int64_t damage;
    int32_t hp;
} M_BOSS_PROGRESS;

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
    [SCENE_DIALOGUE] = "dialogue",
    [SCENE_DIALOGUE_BAD] = "dialogue_bad",
    [SCENE_GAME_OVER] = "game_over",
    [SCENE_MAIN_END_FADE] = "main_end_fade",
    [SCENE_ENDING] = "ending",
    [SCENE_NAME_ENTRY_DELAY] = "name_entry_delay",
    [SCENE_NAME_ENTRY] = "name_entry",
    [SCENE_CUTSCENE] = "cutscene",
    [SCENE_STAFF_ROLL] = "staff_roll",
    [SCENE_VERDICT] = "verdict",
    [SCENE_CONGRATULATIONS] = "congratulations",
};

// Gives the ups from Start that pick each entry of the main menu.
static const RECORDER_VALUE m_TitleEntries[] = {
    { "start", 0 },      { "quit", 1 },  { "option", 2 },
    { "music_room", 3 }, { "score", 4 }, { "extra", 5 },
};

// Gives the rights that pick each character on the shot selection.
static const RECORDER_VALUE m_Characters[] = {
    { "reimu", 0 },
    { "marisa", 1 },
};

static const RECORDER_PARAM m_TitleParams[] = {
    { "entry", m_TitleEntries, ARRAY_SIZE(m_TitleEntries) },
};

// Takes the difficulty in rights from Normal on the options' rank.
static const RECORDER_PARAM m_DifficultyParams[] = {
    {
        "difficulty",
        g_RecorderDifficulties,
        ARRAY_SIZE(g_RecorderDifficulties),
    },
};

static const RECORDER_PARAM m_CharacterParams[] = {
    { "character", m_Characters, ARRAY_SIZE(m_Characters) },
};

// Takes the shot type in downs on the shot selection.
static const RECORDER_PARAM m_ShotParams[] = {
    { "shot", g_RecorderShotTypes, ARRAY_SIZE(g_RecorderShotTypes) },
};

static const RECORDER_PARAM m_StartParams[] = {
    { .name = "difficulty" },
    { .name = "character" },
    { .name = "shot" },
};

// Walks the menus by keyboard, one expansion per menu: `boot` accepts the
// setup and skips the logo up to the main menu, whose cursor `title` and
// `difficulty` leave on Start; `difficulty` sets the rank in the options.
// The shot selection takes the character and the shot with focus held.
// `start` walks them into the first stage.
static const RECORDER_EXPANSION m_Expansions[] = {
    {
        .name = "boot",
        .body = "tap shot+ok hold 4 wait 56 repeat 3\n"
                "wait until scene title\n"
                "wait until frame 840\n",
    },
    RECORDER_EXPANSION_OF(
        "title", m_TitleParams,
        "tap up repeat $entry hold 4 wait 44\n"
        "tap ok hold 4\n"),
    RECORDER_EXPANSION_OF(
        "difficulty", m_DifficultyParams,
        "title option\n"
        "wait 44\n"
        "tap right repeat $difficulty hold 4 wait 44\n"
        "tap cancel hold 4 wait 44\n"
        "tap down repeat 2 hold 4 wait 44\n"),
    RECORDER_EXPANSION_OF(
        "character", m_CharacterParams,
        "wait until scene select\n"
        "tap focus hold 96\n"
        "tap focus+right repeat $character hold 4\n"
        "tap focus hold 60\n"
        "tap focus+ok hold 4\n"),
    RECORDER_EXPANSION_OF(
        "shot", m_ShotParams,
        "tap focus hold 92\n"
        "tap focus+down repeat $shot hold 4\n"
        "tap focus hold 60\n"
        "tap focus+ok hold 4\n"),
    RECORDER_EXPANSION_OF(
        "start", m_StartParams,
        "boot\n"
        "difficulty $difficulty\n"
        "title start\n"
        "character $character\n"
        "shot $shot\n"
        "wait until scene gameplay\n"),
    // `give_up` answers the continue prompt No, which stage 6 does not ask.
    {
        .name = "give_up",
        .body = "tap cancel until scene name_entry_delay hold 4 wait 44\n",
    },
    // `finish` takes the ending, the staff roll and the name entry back to
    // the title menu.
    {
        .name = "finish",
        .body = "tap shot+ok until scene title hold 4 wait 44\n"
                "wait 30\n",
    },
};

static const RECORDER_SESSION *m_Session;
static bool m_Initialized;
static bool m_InGameplay;
static bool m_InMain;
static int32_t m_Frame;
static int32_t m_Setbacks;
static uint8_t m_Misses;
static bool m_DeathCounted;
static M_BOSS_PROGRESS m_BossProgress;

static RESULT M_Load(const RECORDER_SESSION *const session)
{
    m_Session = session;
    MUST(SdlHost_MountBuiltinFiles(Host_GetFiles()));
    MUST(SdlHost_ResetFonts(false));
    Settings_Reset();
    m_InGameplay = false;
    m_InMain = false;
    m_Frame = 0;
    m_Setbacks = 0;
    m_Misses = 0;
    m_DeathCounted = false;
    memset(&m_BossProgress, 0, sizeof(m_BossProgress));
    m_Initialized = true;
    return g_GameDesc.init();
}

static bool M_IsPlaying(void)
{
    return g_Gameplay->actors_started && g_Gameplay->frame > 0
        && g_Session->demo == 0;
}

static void M_UpdateBossProgress(void)
{
    if (!m_InGameplay || *g_ProgramKind != PROGRAM_MAIN || g_Session->demo != 0
        || !g_Gameplay->actors_started
        || RecorderGame_GetOpenScene() == SCENE_GAME_OVER) {
        m_BossProgress.active = false;
        return;
    }
    const uint8_t phase = Boss_GetPhase();
    const uint16_t frame = g_Gameplay->frame;
    const int32_t hp = Boss_GetHp();
    const uint8_t continues = g_Score->digits[0];
    if (!m_BossProgress.active || m_BossProgress.stage != g_Session->stage) {
        memset(&m_BossProgress, 0, sizeof(m_BossProgress));
        m_BossProgress.active = true;
        m_BossProgress.stage = g_Session->stage;
        m_BossProgress.phase = phase;
        m_BossProgress.frame = frame;
        m_BossProgress.hp = hp;
        m_BossProgress.continues = continues;
        return;
    }
    // Mugetsu's final phase gives way to Gengetsu's phase zero. Count the
    // transitions so that this handover still moves the score forward.
    const uint16_t elapsed = (uint16_t)(frame - m_BossProgress.frame);
    if (continues == m_BossProgress.continues) {
        if (phase != m_BossProgress.phase) {
            m_BossProgress.phase_changes++;
            m_BossProgress.phase_frames = 0;
        } else {
            m_BossProgress.phase_frames += elapsed;
            m_BossProgress.damage += MAX(0, m_BossProgress.hp - hp);
        }
        m_BossProgress.frames += elapsed;
    }
    m_BossProgress.phase = phase;
    m_BossProgress.frame = frame;
    m_BossProgress.hp = hp;
    m_BossProgress.continues = continues;
}

static void M_ObserveSetbacks(void)
{
    const bool main = m_InGameplay && *g_ProgramKind == PROGRAM_MAIN
        && g_Gameplay->begun && g_Session->demo == 0;
    if (!main) {
        m_InMain = false;
        m_DeathCounted = false;
        return;
    }
    const uint8_t misses = g_Session->misses;
    if (!m_InMain || misses < m_Misses) {
        m_Misses = misses;
        m_DeathCounted = false;
    }
    const int32_t lost = misses - m_Misses;
    m_Setbacks += MAX(0, lost - (m_DeathCounted ? 1 : 0));
    m_DeathCounted |= lost > 0;
    // Player_Update decrements protection before resolving the latched hit.
    const bool hit = g_Gameplay->actors_started && g_Player->hit
        && g_Player->invincibility <= 1 && g_Session->bombs == 0;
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
    m_Misses = misses;
    m_InMain = true;
}

static bool M_Tick(const void *const input)
{
    INPUT_SAMPLE sample = *(const INPUT_SAMPLE *)input;
    sample.frame_microseconds = ((uint64_t)m_Frame * 1000 + 59) / 60 * 1000;
    sample.origin_microseconds = 0;
    sample.scanout_microseconds = sample.frame_microseconds;
    m_Frame++;
    const bool running = g_GameDesc.tick(&sample);
    if (!m_InGameplay && M_IsPlaying()) {
        m_InGameplay = true;
    }
    M_ObserveSetbacks();
    M_UpdateBossProgress();
    return running;
}

static int32_t M_GetSetbacks(void)
{
    return m_Setbacks;
}

static RECORDER_SCORE M_GetScore(void)
{
    RECORDER_SCORE score = { .count = RECORDER_SCORE_MAX };
    if (!m_InGameplay) {
        return score;
    }
    score.values[0] = g_Session->stage;
    const uint8_t *const digits =
        g_Gameplay->begun ? g_Score->digits : g_Session->score;
    int64_t points = 0;
    for (int i = 7; i >= 1; i--) {
        points = points * 10 + digits[i];
    }
    const bool cleared = *g_ProgramKind == PROGRAM_ENDING
        && (g_Session->end_sequence == END_SEQUENCE_EXTRA
            || g_Session->end_sequence == END_SEQUENCE_GOOD
            || g_Session->end_sequence == END_SEQUENCE_BAD);
    score.values[1] = cleared;
    score.values[4] = points;
    if (m_BossProgress.active || cleared) {
        score.values[2] = m_BossProgress.phase_changes;
        // Both sisters' final patterns and Gengetsu's timed lead-in
        // advance by surviving their clock. Invincible hits and item
        // pickups can award points without bringing that end closer.
        const bool timed = m_BossProgress.stage == STAGE_EXTRA
            && m_BossProgress.phase >= 6 && m_BossProgress.phase <= 8;
        score.values[3] =
            timed ? m_BossProgress.phase_frames : m_BossProgress.damage;
        score.values[4] = timed ? m_BossProgress.damage : points;
        score.values[5] = timed ? points : m_BossProgress.frames;
    }
    return score;
}

static bool M_HasEnded(void)
{
    return m_InGameplay
        && (*g_ProgramKind != PROGRAM_MAIN
            || RecorderGame_GetOpenScene() == SCENE_GAME_OVER);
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
    FAIL_IF(!m_InGameplay, "the run never reached gameplay");
    const char *const header = "backend clock pinned\n";
    return RecorderGame_SaveCase(m_Session, path, header, inputs, frames);
}

static void M_Unload(void)
{
    if (m_Initialized) {
        g_GameDesc.shutdown();
        m_Initialized = false;
    }
}

#define M_SAVE(name) name,
static const char *const m_Private[] = { TH04_SAVES(M_SAVE) };
#undef M_SAVE

int main(int argc, char **argv)
{
    const RECORDER_GAME game = {
        .program = "th04record",
        .input_schema = &g_InputSchema,
        .harness = &g_Th04Harness,
        .desc = &g_GameDesc,
        .private_paths = m_Private,
        .private_count = ARRAY_SIZE(m_Private),
        .bot_ini = "replay/th04/bot.ini",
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
