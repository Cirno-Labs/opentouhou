#include "replay/recorder.h"

#include "replay/recorder/steer.h"
#include "replay/th08/harness.h"
#include "th08/buttons.h"
#include "th08/game.h"
#include "th08/gui.h"
#include "th08/main.h"
#include "th08/player.h"
#include "th08/progress.h"
#include "th08/replay.h"
#include "th08/saves.h"
#include "th08/scene.h"
#include "th08/scenes/title.h"
#include "th08/session.h"
#include "th08/settings.h"

#include "core/base/hook.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/host/sdl/fonts.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "stg/random.h"

// Records a th08 run as th08record, from the title that the game boots
// into on a fresh save. `title` clears every stage first, so that each
// entry and practice stage is open; `start` keeps the fresh save. The
// expansions `continue` and `finish` lead a lost or cleared run into an
// ending.

static const char *const m_Stages[] = {
    "1", "2", "3", "4a", "4b", "5", "6a", "6b", "extra",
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
    [SCENE_SPELL_SELECT] = "spell_select",
};

// Gives the downs from Start that pick each entry of the title menu, all
// open as `unlock` clears every stage.
static const RECORDER_VALUE m_TitleEntries[] = {
    { "start", 0 },      { "extra", 1 },  { "spell_practice", 2 },
    { "practice", 3 },   { "replay", 4 }, { "result", 5 },
    { "music_room", 6 }, { "option", 7 }, { "quit", 8 },
};

// Gives the downs from Normal that pick each difficulty; Extra is the
// only one of its menu.
static const RECORDER_VALUE m_Difficulties[] = {
    { "easy", 3 },    { "normal", 0 }, { "hard", 1 },
    { "lunatic", 2 }, { "extra", 0 },
};

// Gives the rights that pick each team, then each character alone, on the
// character menu.
static const RECORDER_VALUE m_Characters[] = {
    { "barrier_team", 0 }, { "magic_team", 1 }, { "scarlet_team", 2 },
    { "ghost_team", 3 },   { "reimu", 4 },      { "yukari", 5 },
    { "marisa", 6 },       { "alice", 7 },      { "sakuya", 8 },
    { "remilia", 9 },      { "youmu", 10 },     { "yuyuko", 11 },
};

// Gives the downs that pick each stage on the practice menu.
static const RECORDER_VALUE m_PracticeStages[] = {
    { "1", 0 },  { "2", 1 }, { "3", 2 },  { "4a", 3 },
    { "4b", 4 }, { "5", 5 }, { "6a", 6 }, { "6b", 7 },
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

static const RECORDER_PARAM m_StageParams[] = {
    { "stage", m_PracticeStages, ARRAY_SIZE(m_PracticeStages) },
};

static const RECORDER_PARAM m_ReplayParams[] = { { .name = "slot" } };

static const RECORDER_PARAM m_StartParams[] = {
    { "character", m_Characters, ARRAY_SIZE(m_Characters) },
    { .name = "difficulty" },
};

static const RECORDER_PARAM m_PracticeParams[] = {
    { .name = "character" },
    { .name = "difficulty" },
    { .name = "stage" },
};

// Walks the title's menus as a player would, one expansion per menu: the
// title from boot, then the select's difficulty, character and practice
// stage, or the replay menu's slot, whose replay plays from its first
// stage at normal speed. `start` and `practice` walk them into a run;
// `start` picks the character itself, so that it ends on the first stage's
// first frame, where `rpy` begins.
static const RECORDER_EXPANSION m_Expansions[] = {
    RECORDER_EXPANSION_OF(
        "title", m_TitleParams,
        "unlock\n"
        "wait until frame 120\n"
        "tap down repeat $entry wait 10\n"
        "tap shoot\n"),
    RECORDER_EXPANSION_OF(
        "difficulty", m_DifficultyParams,
        "wait until scene select\n"
        "wait until frame 240\n"
        "wait 30\n"
        "tap down repeat $difficulty wait 10\n"
        "tap shoot wait 60\n"),
    RECORDER_EXPANSION_OF(
        "character", m_CharacterParams,
        "wait until scene select\n"
        "tap right repeat $character wait 10\n"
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
        "wait until frame 120\n"
        "tap shoot\n"
        "difficulty $difficulty\n"
        "wait until scene select\n"
        "tap right repeat $character wait 10\n"
        "tap shoot\n"
        "wait until scene gameplay\n"),
    // Walks into the Extra stage as `start` into the first; Extra has to
    // be open, as `cheat` opens it.
    RECORDER_EXPANSION_OF(
        "extra", m_CharacterParams,
        "title extra\n"
        "difficulty extra\n"
        "wait until scene select\n"
        "tap right repeat $character wait 10\n"
        "tap shoot\n"
        "wait until scene gameplay\n"),
    // Enters the score browser's cheat from boot, as a player can on the
    // original, which opens Final B, Extra and the characters alone: Result
    // is three downs from Start past the locked entries, and the cursor
    // comes back to Start.
    {
        .name = "cheat",
        .body = "wait until frame 120\n"
                "tap down repeat 3 wait 18\n"
                "tap shoot wait 88\n"
                "tap shoot wait 58\n"
                "tap focus hold 3\n"
                "tap focus+right hold 3\n"
                "tap focus hold 3\n"
                "tap focus+right hold 3\n"
                "tap focus hold 3\n"
                "tap focus+right hold 3\n"
                "tap focus hold 3\n"
                "tap focus+right hold 3\n"
                "tap focus hold 3\n"
                "tap focus+left hold 3\n"
                "tap focus hold 3\n"
                "tap focus+cheat hold 3\n"
                "tap focus hold 3\n"
                "tap focus+cheat hold 3\n"
                "tap focus hold 3\n"
                "tap focus+quit hold 3\n"
                "tap focus hold 3\n"
                "tap focus+quit hold 3\n"
                "tap focus hold 3\n"
                "tap focus+quit hold 3\n"
                "tap focus hold 3\n"
                "wait 40\n"
                "tap bomb until scene title wait 38\n"
                "wait 220\n"
                "tap up repeat 5 wait 18\n",
    },
    // Answers the continue prompt that the last life's loss opens Yes, as
    // the cursor rests on No.
    {
        .name = "continue",
        .body = "wait 50\n"
                "tap up wait 10\n"
                "tap shoot\n",
    },
    // Plays from the last stage's clear through the ending and the staff
    // roll, then the score entry: Menu ends the name, Shoot leaves the
    // statistics once they take it, 90 frames in, Right moves the replay
    // prompt to No and Shoot takes it.
    {
        .name = "finish",
        .body = "tap shoot until scene score_entry wait 28\n"
                "wait 60\n"
                "tap menu wait 18\n"
                "wait 100\n"
                "tap shoot wait 48\n"
                "tap right wait 18\n"
                "tap shoot wait 18\n"
                "wait until scene title\n"
                "wait 30\n",
    },
    RECORDER_EXPANSION_OF(
        "practice", m_PracticeParams,
        "title practice\n"
        "difficulty $difficulty\n"
        "character $character\n"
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
    FAIL_IF(!Scene_IsOpen(SCENE_TITLE), "the game did not reach the title");
    m_Deaths = (int32_t)g_Session->stats.deaths;
    m_Setbacks = 0;
    m_DeathCounted = false;
    m_Saves = 0;
    return OK;
}

// Runs the title's info screens within the frame, without input, as the
// original does and native_port.c follows.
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
            || (int32_t)g_Session->player.bombs == 0);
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
        .stage = g_Session->run.stage,
        .ended = Scene_IsOpen(SCENE_SCORE_ENTRY),
        .setbacks = m_Setbacks,
        .score = M_GetScore(),
    };
}

static RESULT M_Save(
    const char *const path, const void *const inputs [[maybe_unused]],
    const int32_t frames [[maybe_unused]])
{
    Saves_Free();
    // Replay_Save writes nothing after the recording was discarded. Do not
    // replace an output file until a complete recording is available.
    WRITER buffer;
    Writer_OpenBuffer(&buffer, &g_HeapAllocator, path);
    const REPLAY_SAVE_INFO info = { .name = "", .date = "01/01" };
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

// Reads an rpy, whose stages, by STAGE_NUMBER, hold a word from each calc
// after an empty first one.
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
    for (int32_t s = 0; s < (int32_t)ARRAY_SIZE(rpy->stages); s++) {
        const REPLAY_STAGE *const stage = rpy->stages[s];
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
        out->stages[s] = (RECORDER_REPLAY_STAGE) {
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
        .lives = (int32_t)g_Session->player.lives,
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

// Holds the run that a restart starts again, and the presses tried: the
// title's rows up (below 0) or down, and the rights on the character
// select, whose cursor stays or goes back to the first team.
typedef struct {
    RECORDER_SESSION *session;
    int32_t difficulty;
    int32_t shot_index;
    int32_t moves;
    int32_t rights;
} M_RUN;

static M_RUN M_GetRun(RECORDER_SESSION *const session)
{
    return (M_RUN) {
        .session = session,
        .difficulty = g_Session->run.difficulty,
        .shot_index = g_Session->run.shot_index,
    };
}

// Moves the title's rows, confirms the row and the difficulty, whose
// cursor stays, moves the character's and confirms it, and checks that
// the same run started.
static RESULT M_StartFrom(const M_RUN *const run)
{
    RECORDER_SESSION *const session = run->session;
    const int32_t count = run->moves < 0 ? -run->moves : run->moves;
    const uint32_t move = run->moves < 0 ? BUTTONS_MASK_up : BUTTONS_MASK_down;
    for (int32_t i = 0; i < count; i++) {
        RecorderSession_Tap(session, move, 2, 18);
    }
    RecorderSession_Tap(session, BUTTONS_MASK_shoot, 2, 58);
    RecorderSession_Tap(session, BUTTONS_MASK_shoot, 2, 58);
    for (int32_t i = 0; i < run->rights; i++) {
        RecorderSession_Tap(session, BUTTONS_MASK_right, 2, 18);
    }
    RecorderSession_Step(session, BUTTONS_MASK_shoot);
    for (int32_t t = 0; !M_SampleStage().running; t++) {
        FAIL_IF(t >= 600, "the menus did not start a run");
        RecorderSession_Step(session, 0);
    }
    const bool same = g_Session->run.difficulty == run->difficulty
        && g_Session->run.shot_index == run->shot_index;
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

// Starts run again from the title, by the first presses that a fork finds
// to start it.
static RESULT M_StartRun(M_RUN *const run)
{
    for (size_t i = 0; i < 2 * ARRAY_SIZE(m_TitleMoves); i++) {
        run->moves = m_TitleMoves[i / 2];
        run->rights = i % 2 == 0 ? 0 : run->shot_index;
        bool started = false;
        RecorderSteer_Probe(M_ProbeStart, run, &started, sizeof(started));
        if (started) {
            return M_StartFrom(run);
        }
    }
    return FAIL("no title row starts the run");
}

// Quits from the pause menu, which a stage's first frames do not open.
static RESULT M_QuitToTitle(RECORDER_SESSION *const session)
{
    for (int32_t t = 0; !Scene_IsOpen(SCENE_PAUSE); t++) {
        FAIL_IF(t >= 120, "the pause menu did not open");
        RecorderSession_Step(session, t % 2 == 0 ? BUTTONS_MASK_menu : 0);
    }
    RecorderSession_StepN(session, 0, 20);
    RecorderSession_Tap(session, BUTTONS_MASK_quit, 1, 0);
    return M_WaitForTitle(session);
}

// Quits from the pause menu and starts the same run from the title.
static RESULT M_Restart(RECORDER_SESSION *const session)
{
    M_RUN run = M_GetRun(session);
    MUST(M_QuitToTitle(session));
    return M_StartRun(&run);
}

// Quits to the title, plays practice stage 1 on the menus' cursors, flying
// up into it without shooting to the game over, and saves a replay to the
// next slot, which draws three times, then starts the same run again.
// Every start, quit and stage frame draws an even count.
static RESULT M_Flip(
    RECORDER_SESSION *const session, const int32_t way [[maybe_unused]])
{
    M_RUN run = M_GetRun(session);
    MUST(M_QuitToTitle(session));
    // Practice Start is the fourth row; locked rows are skipped. A quit
    // from Extra returns to Extra Start, one row below Start.
    const int32_t downs = 1 + (Progress_AnyShotHasExtraOpen() ? 1 : 0)
        + (Progress_AnyShotHasClearedFinalA() ? 1 : 0)
        - (run.difficulty >= DIFFICULTY_EXTRA ? 1 : 0);
    for (int32_t i = 0; i < downs; i++) {
        RecorderSession_Tap(session, BUTTONS_MASK_down, 2, 18);
    }
    for (int32_t i = 0; i < 4; i++) {
        RecorderSession_Tap(session, BUTTONS_MASK_shoot, 2, 58);
    }
    for (int32_t t = 0; !Scene_IsOpen(SCENE_SCORE_ENTRY); t++) {
        FAIL_IF(t >= 20000, "practice did not take every life");
        // Up, then up-left, then up-right, 30 frames each.
        static const uint32_t sides[] = {
            0,
            BUTTONS_MASK_left,
            BUTTONS_MASK_right,
        };
        const uint32_t presses = BUTTONS_MASK_up | sides[t % 90 / 30];
        RecorderSession_Step(session, presses);
    }
    // The replay prompt opens on Yes; the name ends on its ninth letter.
    RecorderSession_StepN(session, 0, 30);
    RecorderSession_Tap(session, BUTTONS_MASK_shoot, 2, 38);
    for (int32_t i = 0; i < m_Saves; i++) {
        RecorderSession_Tap(session, BUTTONS_MASK_down, 2, 18);
    }
    m_Saves++;
    for (int32_t k = 0; k < 13 && Scene_IsOpen(SCENE_SCORE_ENTRY); k++) {
        RecorderSession_Tap(session, BUTTONS_MASK_shoot, 2, 38);
    }
    // Bomb backs out of the practice menus to the title.
    for (int32_t k = 0;
         k < 20 && !(Scene_IsOpen(SCENE_TITLE) && Title_IsIdle()); k++) {
        RecorderSession_Tap(session, BUTTONS_MASK_bomb, 2, 38);
    }
    MUST(M_WaitForTitle(session));
    return M_StartRun(&run);
}

// Releases the loader of a stage that waits for shoot or confirm at its
// end; confirm, unused in play, does it in the calc that it is pressed.
static uint32_t M_Handover(const int32_t next)
{
    return Session_LoadWaitsForPress(next) ? BUTTONS_MASK_confirm : 0;
}

// Answers stage 5's choice of the final stage, which opens on Final B as
// every stage is cleared: Up picks Final A, Shoot takes it.
static bool M_Answer(const int32_t next, uint32_t *const presses)
{
    if (g_Session->run.stage != STAGE_5 || next != STAGE_6A
        || g_Session->run.clear_level == 0) {
        return false;
    }
    if (Gui_IsMsgRunning()) {
        const int32_t phase = g_Session->run.stage_frames % 16;
        *presses = 0;
        if (phase < 2) {
            *presses = BUTTONS_MASK_up;
        } else if (phase >= 8 && phase < 10) {
            *presses = BUTTONS_MASK_shoot;
        }
    }
    return true;
}

static const RECORDER_REPLAY_HOOKS m_ReplayHooks = {
    .load = M_LoadReplay,
    .sample = M_SampleStage,
    .rng_seed = M_GetSeed,
    .rng_next = M_GetNextSeed,
    .restart = M_Restart,
    .flip = M_Flip,
    .flip_ways = 1,
    .handover = M_Handover,
    .answer = M_Answer,
    .skip = BUTTONS_MASK_skip,
};

static void M_Unload(void)
{
    if (m_Started) {
        g_GameDesc.shutdown();
        m_Started = false;
    }
    Hook_Clear();
}

int main(int argc, char **argv)
{
    const RECORDER_GAME game = {
        .program = "th08record",
        .input_schema = &g_InputSchema,
        .harness = &g_Th08Harness,
        .desc = &g_GameDesc,
        .bot_ini = "replay/th08/bot.ini",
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
