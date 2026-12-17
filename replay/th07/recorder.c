#include "replay/recorder.h"

#include "replay/th07/harness.h"
#include "th07/buttons.h"
#include "th07/data.h"
#include "th07/game.h"
#include "th07/game_time.h"
#include "th07/playfield.h"
#include "th07/progress.h"
#include "th07/replay.h"
#include "th07/saves.h"
#include "th07/scene.h"
#include "th07/scenes/title.h"
#include "th07/session.h"
#include "th07/settings.h"

#include "core/base/utils.h"
#include "core/config.h"
#include "core/io/writer.h"
#include "stg/random.h"

// Records a th07 run as th07record, from the title that the game boots
// into with every stage cleared, so that practice offers each stage.
//
// The score is the stage progress, then the boss phases passed, the
// damage dealt to enemies since the last one, the margin to the nearest
// bullet or laser, and the pull towards the nearest enemy, as
// replay/th02/recorder.c scores a run but without the per-stage reset: a
// practice run plays one stage.

static const char *const m_Stages[] = {
    "1", "2", "3", "4", "5", "6", "extra", "phantasm",
};

static const char *const m_Scenes[SCENE_COUNT] = {
    [SCENE_TITLE] = "title",
    [SCENE_GAMEPLAY] = "gameplay",
    [SCENE_SCORE_BROWSE] = "score_browse",
    [SCENE_SCORE_ENTRY] = "score_entry",
    [SCENE_MUSIC_ROOM] = "music_room",
    [SCENE_ENDING] = "ending",
    [SCENE_PAUSE] = "pause",
    [SCENE_OPTIONS] = "options",
    [SCENE_SELECT] = "select",
    [SCENE_GAME_OVER] = "game_over",
    [SCENE_BONUS] = "bonus",
};

// Gives the downs from Start that pick each entry of the title menu, all
// open as every stage is cleared.
static const RECORDER_VALUE m_TitleEntries[] = {
    { "start", 0 },  { "extra", 1 },      { "practice", 2 }, { "replay", 3 },
    { "result", 4 }, { "music_room", 5 }, { "option", 6 },   { "quit", 7 },
};

// Gives the downs that pick each difficulty: from Normal, or from Extra on
// the Extra menu.
static const RECORDER_VALUE m_Difficulties[] = {
    { "easy", 3 },    { "normal", 0 }, { "hard", 1 },
    { "lunatic", 2 }, { "extra", 0 },  { "phantasm", 1 },
};

// Gives the rights that pick each character on the character menu.
static const RECORDER_VALUE m_Characters[] = {
    { "reimu", 0 },
    { "marisa", 1 },
    { "sakuya", 2 },
};

static const RECORDER_PARAM m_TitleParams[] = {
    { "entry", m_TitleEntries, ARRAY_SIZE(m_TitleEntries) },
};

static const RECORDER_PARAM m_DifficultyParams[] = {
    { "difficulty", m_Difficulties, ARRAY_SIZE(m_Difficulties) },
};

static const RECORDER_PARAM m_CharacterParams[] = {
    { "character", m_Characters, ARRAY_SIZE(m_Characters) },
};

static const RECORDER_PARAM m_ShotParams[] = {
    { "shot", g_RecorderShotTypes, ARRAY_SIZE(g_RecorderShotTypes) },
};

static const RECORDER_PARAM m_StageParams[] = {
    {
        "stage",
        g_RecorderPracticeStages,
        ARRAY_SIZE(g_RecorderPracticeStages),
    },
};

static const RECORDER_PARAM m_ReplayParams[] = { { .name = "slot" } };

static const RECORDER_PARAM m_StartParams[] = {
    { .name = "character" },
    { .name = "shot" },
    { .name = "difficulty" },
};

static const RECORDER_PARAM m_PracticeParams[] = {
    { .name = "character" },
    { .name = "shot" },
    { .name = "difficulty" },
    { .name = "stage" },
};

// Walks the title's menus as a player would, one expansion per menu: the
// title from boot, then the select's difficulty, character, shot and
// practice stage, or the replay menu's slot, whose replay plays from its
// first stage at normal speed. `start` and `practice` walk them into a
// run.
static const RECORDER_EXPANSION m_Expansions[] = {
    RECORDER_EXPANSION_OF(
        "title", m_TitleParams,
        "wait until frame 240\n"
        "tap down repeat $entry wait 10\n"
        "tap shoot\n"),
    RECORDER_EXPANSION_OF(
        "difficulty", m_DifficultyParams,
        "wait until scene select\n"
        "wait until frame 360\n"
        "tap down repeat $difficulty wait 10\n"
        "tap shoot wait 60\n"),
    RECORDER_EXPANSION_OF(
        "character", m_CharacterParams,
        "wait until scene select\n"
        "tap right repeat $character wait 10\n"
        "tap shoot wait 60\n"),
    RECORDER_EXPANSION_OF(
        "shot", m_ShotParams,
        "tap down repeat $shot wait 10\n"
        "tap shoot wait 60\n"),
    RECORDER_EXPANSION_OF(
        "stage", m_StageParams,
        "tap down repeat $stage wait 10\n"
        "tap shoot\n"),
    RECORDER_EXPANSION_OF(
        "replay", m_ReplayParams,
        "wait 80\n"
        "tap down repeat $slot wait 10\n"
        "tap shoot wait 60\n"
        "tap shoot wait 60\n"
        "tap shoot\n"),
    RECORDER_EXPANSION_OF(
        "start", m_StartParams,
        "title start\n"
        "difficulty $difficulty\n"
        "character $character\n"
        "shot $shot\n"
        "wait until scene gameplay\n"),
    RECORDER_EXPANSION_OF(
        "practice", m_PracticeParams,
        "title practice\n"
        "difficulty $difficulty\n"
        "character $character\n"
        "shot $shot\n"
        "stage $stage\n"
        "wait until scene gameplay\n"),
};

static bool m_Started;
static int32_t m_Lives;
static int32_t m_Setbacks;

static RESULT M_Load(const RECORDER_SESSION *const session)
{
    MUST(Data_Mount());
    Settings_Reset();
    Random_Seed(0);
    Playfield_Reset();
    Progress_Reset();
    Replay_Reset();
    Session_Reset();
    GameTime_Reset();
    m_Started = true;
    // Reads the replays that `file` steps add, as main.c does.
    Saves_Load();
    MUST(Game_Init());
    const BUTTONS_SAMPLE none = {};
    const CHAIN_RUN warmup = Game_WarmUp(&none);
    FAIL_IF(warmup == CHAIN_RUN_QUIT, "the game quit while booting");
    FAIL_IF(!Scene_IsOpen(SCENE_TITLE), "the game did not reach the title");
    Progress_ClearAllStages();
    m_Lives = (int32_t)g_Session->player.lives;
    m_Setbacks = 0;
    return OK;
}

// Runs the title's info screens within the frame, without input, as the
// original does and native_port.c follows. Counts each life lost as a
// setback.
static bool M_Tick(const void *const input)
{
    bool running = Game_Tick(input);
    const BUTTONS_SAMPLE none = {};
    while (running && Scene_IsOpen(SCENE_TITLE) && Title_IsSplashing()) {
        running = Game_Tick(&none);
    }
    Saves_ScanReplays();
    const int32_t lives = (int32_t)g_Session->player.lives;
    m_Setbacks += lives < m_Lives ? m_Lives - lives : 0;
    m_Lives = lives;
    return running;
}

// Gives whether the stage was cleared, then the game's own score: a run
// scores by killing, collecting and getting on through the stage, and a
// dialogue or any wait adds nothing to it.
static RECORDER_SCORE M_GetScore(void)
{
    return (RECORDER_SCORE) {
        .values = {
            g_Session->run.game_cleared ? 1 : 0,
            g_Session->score.value,
        },
        .count = 2,
    };
}

// Ends the run at the result scene, which practice reaches both after a
// clear and after the last life.
static RECORDER_STATE M_Sample(void)
{
    return (RECORDER_STATE) {
        .playing = Scene_IsOpen(SCENE_GAMEPLAY),
        .stage = g_Session->run.stage - 1,
        .ended = Scene_IsOpen(SCENE_SCORE_ENTRY),
        .setbacks = m_Setbacks,
        .score = M_GetScore(),
    };
}

// Saves the run at path. Drops the score save that play queues first,
// since nothing mounts score.dat.
static RESULT M_Save(
    const char *const path, const void *const inputs, const int32_t frames)
{
    Saves_Free();
    WRITER writer;
    MUST(Writer_OpenFile(&writer, path));
    const REPLAY_SAVE_INFO info = { .name = "", .date = "01/01/01" };
    const RESULT result = Replay_Save(&writer, &info);
    const RESULT closed = Writer_Close(&writer);
    MUST(result);
    return closed;
}

static void M_Unload(void)
{
    if (m_Started) {
        Game_Shutdown();
        Saves_Free();
        m_Started = false;
    }
}

int main(int argc, char **argv)
{
    const RECORDER_GAME game = {
        .program = "th07record",
        .input_schema = &g_InputSchema,
        .harness = &g_Th07Harness,
        .bot_ini = "replay/th07/bot.ini",
        .max_frames = 216000,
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
