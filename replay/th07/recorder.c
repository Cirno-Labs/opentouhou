#include "replay/recorder.h"

#include "replay/recorder/steer.h"
#include "replay/th07/harness.h"
#include "th07/buttons.h"
#include "th07/game.h"
#include "th07/gui.h"
#include "th07/main.h"
#include "th07/player.h"
#include "th07/progress.h"
#include "th07/replay.h"
#include "th07/saves.h"
#include "th07/scene.h"
#include "th07/scenes/title.h"
#include "th07/session.h"
#include "th07/settings.h"

#include "core/base/hook.h"
#include "core/base/utils.h"
#include "core/config.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/host/sdl/fonts.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "stg/random.h"

// Records a th07 run as th07record, from the title that the game boots
// into on a fresh save. `title` clears every stage first, so that each
// entry and practice stage is open; `start` keeps the fresh save.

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
// open as `unlock` clears every stage.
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
    { "shot", g_RecorderShotTypes, ARRAY_SIZE(g_RecorderShotTypes) },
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
// run; `start` picks the shot itself, so that it ends on the first
// stage's first frame, where `rpy` begins.
static const RECORDER_EXPANSION m_Expansions[] = {
    RECORDER_EXPANSION_OF(
        "title", m_TitleParams,
        "unlock\n"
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
        "wait until frame 240\n"
        "tap shoot\n"
        "difficulty $difficulty\n"
        "character $character\n"
        "tap down repeat $shot wait 10\n"
        "tap shoot\n"
        "wait until scene gameplay\n"),
    // Plays from the last stage's clear through the ending and the staff
    // roll, then the score entry as continue_no_name_entry_save does: a
    // name typed with a letter erased and ended with Menu, the statistics,
    // the replay prompt left with Bomb.
    {
        .name = "finish",
        .body = "tap shoot until scene ending wait 28\n"
                "tap shoot until scene score_entry wait 58\n"
                "wait 120\n"
                "tap shoot wait 18\n"
                "tap shoot wait 18\n"
                "tap bomb wait 18\n"
                "tap right wait 18 repeat 3\n"
                "tap shoot wait 18\n"
                "tap up wait 18\n"
                "tap shoot wait 18\n"
                "tap menu wait 98\n"
                "tap shoot wait 98\n"
                "tap bomb wait 38\n"
                "tap bomb wait 2\n"
                "wait until scene title\n"
                "wait 60\n",
    },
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
static int32_t m_Deaths;
static int32_t m_Setbacks;
static bool m_DeathCounted;
// Counts the replays that flips saved, each to the next slot.
static int32_t m_Saves;

static void M_OnGameStart(void *const arg [[maybe_unused]], void *const data)
{
    START_STATE *const start = data;
    start->rng_seed = 0;
    start->settings.music = SETTINGS_MUSIC_OFF;
    start->settings.sound = false;
    start->settings.fix_replay_desync = false;
    start->settings.fix_input_lag = false;
}

static RESULT M_Load(const RECORDER_SESSION *const session)
{
    const HOOK_SUBSCRIPTION hook = {
        GAME_EVENT_START,
        M_OnGameStart,
        nullptr,
    };
    MUST(Hook_SubscribeAll(&hook, 1));
    // The game reads its text from the built-in strings.txt.
    MUST(SdlHost_MountBuiltinFiles(Host_GetFiles()));
    Settings_Reset();
    MUST(g_GameDesc.init());
    m_Started = true;
    const BUTTONS_SAMPLE none = {};
    for (int32_t i = 0;
         i < 600 && !(Scene_IsOpen(SCENE_TITLE) && Title_IsIdle()); i++) {
        FAIL_IF(!g_GameDesc.tick(&none), "the game quit while booting");
        NullHost_EndTick();
    }
    FAIL_IF(
        !Scene_IsOpen(SCENE_TITLE) || !Title_IsIdle(),
        "the game did not reach the title");
    m_Deaths = (int32_t)g_Session->stats.deaths;
    m_Setbacks = 0;
    m_DeathCounted = false;
    m_Saves = 0;
    return OK;
}

// Runs the complete tick, including queued saves and host requests. The
// original keeps title splashes within the same frame. Counts life losses.
static bool M_Tick(const void *const input)
{
    bool running = g_GameDesc.tick(input);
    NullHost_EndTick();
    const BUTTONS_SAMPLE none = {};
    while (running && Scene_IsOpen(SCENE_TITLE) && Title_IsSplashing()) {
        running = g_GameDesc.tick(&none);
    }
    const int32_t deaths = (int32_t)g_Session->stats.deaths;
    if (deaths < m_Deaths) {
        m_Deaths = deaths;
        m_DeathCounted = false;
    }
    const int32_t lost = deaths - m_Deaths;
    m_Setbacks += MAX(0, lost - (m_DeathCounted ? 1 : 0));
    m_DeathCounted |= lost > 0;
    const bool pending = Scene_IsOpen(SCENE_GAMEPLAY)
        && g_Player->state.value == PLAYER_DYING
        && (g_Player->state.bomb_window == 0
            || (int32_t)g_Session->player.bombs == 0)
        && g_Player->border_state == PLAYER_BORDER_NONE;
    if (pending && !m_DeathCounted) {
        m_Setbacks++;
        m_DeathCounted = true;
    }
    if (g_Player->state.value != PLAYER_DYING
        && g_Player->state.value != PLAYER_RESPAWNING) {
        m_DeathCounted = false;
    }
    m_Deaths = deaths;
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
    // Replay_Save writes nothing after the recording was discarded. Do not
    // replace an output file until a complete recording is available.
    WRITER buffer;
    Writer_OpenBuffer(&buffer, &g_HeapAllocator, path);
    const REPLAY_SAVE_INFO info = { .name = "", .date = "01/01/01" };
    const RESULT result = Replay_Save(&buffer, &info);
    size_t size = 0;
    uint8_t *const bytes = Writer_TakeBuffer(&buffer, &size);
    Result_Ignore(Writer_Close(&buffer));
    if (!IS_OK(result) || size == 0) {
        Mem_Free(bytes);
        MUST(result);
        return FAIL("no recorded replay to save");
    }
    WRITER writer;
    const RESULT opened = Writer_OpenFile(&writer, path);
    if (IS_OK(opened)) {
        Writer_WriteBytes(&writer, bytes, size);
    }
    Mem_Free(bytes);
    const RESULT closed = Writer_Close(&writer);
    MUST(opened);
    return closed;
}

// Reads an rpy, whose stages, by slot, hold a word from each calc after an
// empty first one. Phantasm keeps its frames in the Extra slot.
static RESULT M_LoadReplay(
    const void *const data, const size_t size, ARENA *const arena,
    RECORDER_REPLAY *const out)
{
    READER reader;
    Reader_OpenBuffer(&reader, data, size, "rpy");
    REPLAY_FILE *rpy = nullptr;
    const RESULT load = Replay_Load(&reader, &rpy);
    Reader_Close(&reader);
    MUST(load);
    for (int32_t slot = 1; slot < (int32_t)ARRAY_SIZE(rpy->stages); slot++) {
        const REPLAY_STAGE *const stage = rpy->stages[slot];
        if (stage == nullptr) {
            continue;
        }
        out->lives = out->lives < 0 ? stage->lives : out->lives;
        uint32_t *const presses = Arena_AllocArrZ(
            arena, (size_t)stage->frame_count, sizeof(uint32_t));
        for (int32_t i = 0; i < stage->frame_count; i++) {
            presses[i] =
                stage->frames[i].buttons & ~(uint32_t)BUTTONS_MASK_menu;
        }
        const bool phantasm = rpy->difficulty == 5 && slot == 7;
        out->stages[phantasm ? slot : slot - 1] = (RECORDER_REPLAY_STAGE) {
            .present = true,
            .seed = stage->rng_seed,
            .presses = presses,
            .count = stage->frame_count,
        };
    }
    Replay_Free(rpy);
    return OK;
}

static RECORDER_STAGE_STATE M_SampleStage(void)
{
    return (RECORDER_STAGE_STATE) {
        .running = Scene_IsOpen(SCENE_GAMEPLAY) && g_Session->run.playing,
        .input_index = g_Session->run.stage_frames + 1,
        .seed = g_Session->run.rng_seed,
        .lives = g_Session->player.lives,
        .out_of_lives = g_Session->run.out_of_lives,
        .cleared = g_Session->run.game_cleared,
        .dialogue = Gui_IsMsgRunning(),
    };
}

static uint16_t M_GetSeed(void)
{
    return g_Random->seed;
}

static uint16_t M_GetNextSeed(const uint16_t seed)
{
    RANDOM_STATE state = { .seed = seed };
    RandomState_U16(&state);
    return state.seed;
}

// Steps until the title's menu waits for a press.
static RESULT M_WaitForTitle(RECORDER_SESSION *const session)
{
    for (int32_t t = 0; !(Scene_IsOpen(SCENE_TITLE) && Title_IsIdle()); t++) {
        FAIL_IF(t >= 1200, "the title did not open");
        RecorderSession_Step(session, 0);
    }
    RecorderSession_StepN(session, 0, 30);
    return OK;
}

// Holds the run that a restart starts again.
typedef struct {
    RECORDER_SESSION *session;
    int32_t difficulty;
    int32_t character;
    int32_t shot_type;
    // Gives the title's rows up (below 0) or down to the run's.
    int32_t moves;
} M_RUN;

static M_RUN M_GetRun(RECORDER_SESSION *const session)
{
    return (M_RUN) {
        .session = session,
        .difficulty = g_Session->run.difficulty,
        .character = g_Session->run.character,
        .shot_type = g_Session->run.shot_type,
    };
}

// Moves the title's rows, then confirms the row and the three selects,
// whose cursors stayed where the run left them, and checks that the same
// run started.
static RESULT M_StartFrom(const M_RUN *const run)
{
    RECORDER_SESSION *const session = run->session;
    const int32_t count = run->moves < 0 ? -run->moves : run->moves;
    const uint32_t move = run->moves < 0 ? BUTTONS_MASK_up : BUTTONS_MASK_down;
    for (int32_t i = 0; i < count; i++) {
        RecorderSession_Tap(session, move, 2, 18);
    }
    for (int32_t i = 0; i < 4; i++) {
        RecorderSession_Tap(session, BUTTONS_MASK_shoot, 2, i < 3 ? 43 : 0);
    }
    for (int32_t t = 0; !M_SampleStage().running; t++) {
        FAIL_IF(t >= 600, "the menus did not start a run");
        RecorderSession_Step(session, 0);
    }
    const bool same = g_Session->run.difficulty == run->difficulty
        && g_Session->run.character == run->character
        && g_Session->run.shot_type == run->shot_type;
    FAIL_IF(!same, "the menus started another run");
    return OK;
}

static void M_ProbeStart(void *const arg, void *const result)
{
    *(bool *)result = IS_OK(M_StartFrom(arg));
}

// Gives the title's moves to try in turn: the cursor rests on Start, on
// Extra Start or on a row near them.
static const int32_t m_TitleMoves[] = { 0, -1, -2, -3, 1, 2, 3 };

// Starts run again from the title, by the first moves that a fork finds
// to start it.
static RESULT M_StartRun(M_RUN *const run)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_TitleMoves); i++) {
        run->moves = m_TitleMoves[i];
        bool started = false;
        RecorderSteer_Probe(M_ProbeStart, run, &started, sizeof(started));
        if (started) {
            return M_StartFrom(run);
        }
    }
    return FAIL("no title row starts the run");
}

// Quits from the pause menu and starts the same run from the title.
// Fails when the calc of play that follows the quit ends the last life:
// the original keeps running its continue menu over the title, which
// there either waits for an answer or, in Extra and Phantasm, at once
// asks for the score entry that the title cannot open. Either way the run
// that the menus pick never starts.
static RESULT M_Restart(RECORDER_SESSION *const session)
{
    M_RUN run = M_GetRun(session);
    RecorderSession_Tap(session, BUTTONS_MASK_menu, 1, 20);
    RecorderSession_Tap(session, BUTTONS_MASK_quit, 1, 0);
    MUST(M_WaitForTitle(session));
    FAIL_IF(g_Session->run.out_of_lives, "the quit ended the last life");
    return M_StartRun(&run);
}

// Lays out the score entry after a game over, up to the replay prompt,
// which the press after the last answers Yes: with a name entry, ended
// with Menu, and the statistics; with the statistics only; and with
// neither. A flip's way picks a layout and the name's cursor: on A, or on
// its end cell.
typedef struct {
    int32_t frame;
    uint32_t presses;
} M_PRESS;

// clang-format off
static const M_PRESS m_SaveLayouts[][4] = {
    { { 120, BUTTONS_MASK_shoot }, { 140, BUTTONS_MASK_shoot },
      { 300, BUTTONS_MASK_menu }, { 400, BUTTONS_MASK_shoot } },
    { { 120, BUTTONS_MASK_shoot } },
    {},
};
// clang-format on

// Loses every life in the stage, flying up without shooting, answers the
// continue prompt No, whose cursor rests there, saves a replay by way and
// starts the same run again. Every start, quit and stage frame draws an
// even count; a replay save three draws.
static RESULT M_Flip(RECORDER_SESSION *const session, const int32_t way)
{
    M_RUN run = M_GetRun(session);
    for (int32_t t = 0; !Scene_IsOpen(SCENE_SCORE_ENTRY); t++) {
        FAIL_IF(t >= 40000, "the stage did not take every life");
        uint32_t presses = 0;
        if (Scene_IsOpen(SCENE_GAME_OVER)) {
            presses = t % 60 < 2 ? BUTTONS_MASK_shoot : 0;
        } else if (M_SampleStage().running) {
            presses = BUTTONS_MASK_up;
            presses |= t % 240 < 120 ? BUTTONS_MASK_left : BUTTONS_MASK_right;
        }
        RecorderSession_Step(session, presses);
    }
    const M_PRESS *const layout = m_SaveLayouts[way / 2];
    int32_t t = 0;
    for (int32_t i = 0; i < 4 && layout[i].presses != 0; i++) {
        RecorderSession_StepN(session, 0, layout[i].frame - t);
        RecorderSession_StepN(session, layout[i].presses, 2);
        t = layout[i].frame + 2;
    }
    RecorderSession_StepN(session, 0, 100);
    RecorderSession_Tap(session, BUTTONS_MASK_shoot, 2, 58);
    for (int32_t i = 0; i < m_Saves; i++) {
        RecorderSession_Tap(session, BUTTONS_MASK_down, 2, 18);
    }
    RecorderSession_Tap(session, BUTTONS_MASK_shoot, 2, 58);
    if (way % 2 == 0) {
        // Up from A, then left, wraps to the end cell.
        RecorderSession_Tap(session, BUTTONS_MASK_up, 2, 18);
        RecorderSession_Tap(session, BUTTONS_MASK_left, 2, 18);
    }
    RecorderSession_Tap(session, BUTTONS_MASK_shoot, 2, 0);
    m_Saves++;
    MUST(M_WaitForTitle(session));
    return M_StartRun(&run);
}

static const RECORDER_REPLAY_HOOKS m_ReplayHooks = {
    .load = M_LoadReplay,
    .sample = M_SampleStage,
    .rng_seed = M_GetSeed,
    .rng_next = M_GetNextSeed,
    .restart = M_Restart,
    .flip = M_Flip,
    .flip_ways = 2 * ARRAY_SIZE(m_SaveLayouts),
    .skip = BUTTONS_MASK_skip,
};

static void M_Unload(void)
{
    if (m_Started) {
        g_GameDesc.shutdown();
        m_Started = false;
    }
}

int main(int argc, char **argv)
{
    const RECORDER_GAME game = {
        .program = "th07record",
        .input_schema = &g_InputSchema,
        .harness = &g_Th07Harness,
        .desc = &g_GameDesc,
        .bot_ini = "replay/th07/bot.ini",
        .max_frames = 216000,
        .stages = m_Stages,
        .stage_count = ARRAY_SIZE(m_Stages),
        .scenes = m_Scenes,
        .scene_count = SCENE_COUNT,
        .expansions = m_Expansions,
        .expansion_count = ARRAY_SIZE(m_Expansions),
        .load = M_Load,
        .unlock = Progress_ClearAllStages,
        .tick = M_Tick,
        .sample = M_Sample,
        .save = M_Save,
        .unload = M_Unload,
        .replay = &m_ReplayHooks,
    };
    return Recorder_Main(&game, argc, argv);
}
