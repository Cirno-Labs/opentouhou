#include "replay/recorder.h"

#include "replay/bot/bot.h"
#include "replay/recorder/snapshot.h"
#include "replay/recorder/steer.h"
#include "replay/th08/harness.h"
#include "th08/buttons.h"
#include "th08/data.h"
#include "th08/game.h"
#include "th08/gui.h"
#include "th08/main.h"
#include "th08/playfield.h"
#include "th08/progress.h"
#include "th08/replay.h"
#include "th08/saves.h"
#include "th08/scene.h"
#include "th08/scenes/title.h"
#include "th08/session.h"
#include "th08/settings.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "stg/random.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if SNAPSHOT_AVAILABLE
    #include <sys/wait.h>
    #include <unistd.h>
#endif

// Records a th08 run as th08record, from the title that the game boots into
// on a fresh save, which `title` unlocks so that practice offers each
// stage, or (with
// --ending MODE DATA RPY OUT) plays an existing .rpy as a live input script
// into an ending and staff roll and writes inputs.txt to OUT.
//
// Modes:
//   finala      Live Stages 1-6A clear -> Final A ending + staff roll
//   finalb      Unlock -> Live Stages 1-6B clear -> Final B ending + staff roll
//   extra       Unlock -> Live Extra clear -> score entry -> title
//   bad         Unlock -> Live Stages 1-5 -> lose all lives in 6B -> Bad ending
//   continue6a  Live Stages 1-5 -> lose lives in 6A -> continue -> bot clears
//               6A -> ending + staff roll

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
static int32_t m_Lives;
static int32_t m_Setbacks;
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
    m_Lives = (int32_t)g_Session->player.lives;
    m_Setbacks = 0;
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
    const int32_t lives = (int32_t)g_Session->player.lives;
    m_Setbacks += lives < m_Lives ? m_Lives - lives : 0;
    m_Lives = lives;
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
    WRITER writer;
    MUST(Writer_OpenFile(&writer, path));
    const REPLAY_SAVE_INFO info = { .name = "", .date = "01/01" };
    const RESULT result = Replay_Save(&writer, &info);
    const RESULT closed = Writer_Close(&writer);
    MUST(result);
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
            presses[i] = stage->frames[i].buttons;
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
    // Practice Start is the fourth row; the cursor skips Extra Start and
    // Spell Practice while they are locked.
    const int32_t downs = 1 + (Progress_AnyShotHasExtraOpen() ? 1 : 0)
        + (Progress_AnyShotHasClearedFinalA() ? 1 : 0);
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

// --- Live-input ending script builder ---

typedef enum {
    M_MODE_FINALA,
    M_MODE_FINALB,
    M_MODE_EXTRA,
    M_MODE_BAD,
    M_MODE_CONTINUE6A,
} M_MODE;

typedef struct {
    uint16_t *words;
    int32_t count;
    int32_t capacity;
} M_RECORD;

static bool M_Step(M_RECORD *const rec, const uint16_t word)
{
    if (rec->count >= rec->capacity) {
        rec->capacity = rec->capacity > 0 ? rec->capacity * 2 : 16384;
        rec->words =
            Mem_ReallocArr(rec->words, (size_t)rec->capacity, sizeof(uint16_t));
    }
    rec->words[rec->count++] = word;
    const BUTTONS_SAMPLE in = Buttons_DecodeWord(word);
    const bool ok = g_GameDesc.tick(&in);
    NullHost_EndTick();
    // Match Native_Main (replay/harness/native.c): while the title shows its
    // unlock info screens (Title_IsSplashing), the original runs a nested
    // modal loop that does not advance the script frame counter.
    while (ok && Scene_IsOpen(SCENE_TITLE) && Title_IsSplashing()) {
        const BUTTONS_SAMPLE zero = {};
        if (!g_GameDesc.tick(&zero)) {
            return false;
        }
    }
    return ok;
}

static void M_StepN(M_RECORD *const rec, const uint16_t word, const int32_t n)
{
    for (int32_t i = 0; i < n; i++) {
        M_Step(rec, word);
    }
}

static void M_Tap(
    M_RECORD *const rec, const uint16_t word, const int32_t hold,
    const int32_t wait)
{
    M_StepN(rec, word, hold);
    M_StepN(rec, 0, wait);
}

static void M_FormatButtons(const uint16_t word, char *const buf, size_t size)
{
    static const struct {
        uint16_t mask;
        const char *name;
    } bits[] = {
        { BUTTONS_MASK_shoot, "shoot" },
        { BUTTONS_MASK_bomb, "bomb" },
        { BUTTONS_MASK_focus, "focus" },
        { BUTTONS_MASK_menu, "menu" },
        { BUTTONS_MASK_up, "up" },
        { BUTTONS_MASK_down, "down" },
        { BUTTONS_MASK_left, "left" },
        { BUTTONS_MASK_right, "right" },
        { BUTTONS_MASK_skip, "skip" },
        { BUTTONS_MASK_quit, "quit" },
        { BUTTONS_MASK_unlock_end, "unlock_end" },
        { BUTTONS_MASK_snapshot, "snapshot" },
        { BUTTONS_MASK_confirm, "confirm" },
        { BUTTONS_MASK_cheat, "cheat" },
        { BUTTONS_MASK_retry, "retry" },
    };
    if (word == 0) {
        snprintf(buf, size, "none");
        return;
    }
    buf[0] = '\0';
    size_t pos = 0;
    for (size_t i = 0; i < ARRAY_SIZE(bits); i++) {
        if ((word & bits[i].mask) != 0) {
            pos += (size_t)snprintf(
                buf + pos, size - pos, "%s%s", pos > 0 ? "+" : "",
                bits[i].name);
        }
    }
}

static RESULT M_WriteScript(
    const char *const path, const M_RECORD *const rec,
    const char *const comment)
{
    FILE *const fp = fopen(path, "w");
    FAIL_IF(fp == nullptr, "cannot open %s for writing", path);
    fprintf(fp, "# %s\n", comment);
    uint16_t prev = 0;
    for (int32_t i = 0; i < rec->count; i++) {
        if (rec->words[i] != prev) {
            char name[128];
            M_FormatButtons(rec->words[i], name, sizeof(name));
            fprintf(fp, "input %d %s\n", i, name);
            prev = rec->words[i];
        }
    }
    fprintf(fp, "frames %d\n", rec->count);
    fclose(fp);
    return OK;
}

// Enters the score browser unlock cheat (unlocks Final B, Extra, solo shots).
// Assumes Title is idle at row 0 (Game Start) and returns to Title idle at
// row 0 (Game Start).
static void M_UnlockAll(M_RECORD *const rec)
{
    // Navigate down 3x to Result (when Extra/Spell Practice are locked).
    M_Tap(rec, BUTTONS_MASK_down, 2, 18);
    M_Tap(rec, BUTTONS_MASK_down, 2, 18);
    M_Tap(rec, BUTTONS_MASK_down, 2, 18);
    M_Tap(rec, BUTTONS_MASK_shoot, 2, 88);
    M_Tap(rec, BUTTONS_MASK_shoot, 2, 58);
    // Focus + right x4, left, cheat x2, quit x3.
    const uint16_t f = BUTTONS_MASK_focus;
    const uint16_t seq[] = {
        BUTTONS_MASK_right, BUTTONS_MASK_right, BUTTONS_MASK_right,
        BUTTONS_MASK_right, BUTTONS_MASK_left,  BUTTONS_MASK_cheat,
        BUTTONS_MASK_cheat, BUTTONS_MASK_quit,  BUTTONS_MASK_quit,
        BUTTONS_MASK_quit,
    };
    M_StepN(rec, f, 3);
    for (size_t i = 0; i < ARRAY_SIZE(seq); i++) {
        M_StepN(rec, (uint16_t)(f | seq[i]), 3);
        M_StepN(rec, f, 3);
    }
    M_StepN(rec, 0, 40);
    // Back out of Result to Title: tap bomb while still in Result, then wait
    // with no input once Title opens (pressing bomb on Title moves the cursor
    // to Quit).
    for (int32_t k = 0; k < 20 && !Scene_IsOpen(SCENE_TITLE); k++) {
        M_StepN(rec, BUTTONS_MASK_bomb, 2);
        for (int32_t w = 0; w < 38 && !Scene_IsOpen(SCENE_TITLE); w++) {
            M_Step(rec, 0);
        }
    }
    for (int32_t w = 0;
         w < 200 && !(Scene_IsOpen(SCENE_TITLE) && Title_IsIdle()); w++) {
        M_Step(rec, 0);
    }
    M_StepN(rec, 0, 20);
    // Move cursor back up 5x from Result (5) to Game Start (0).
    for (int32_t i = 0; i < 5; i++) {
        M_Tap(rec, BUTTONS_MASK_up, 2, 18);
    }
}

static int32_t m_LastDiff = DIFFICULTY_NORMAL;

// Navigates from Title (cursor on Game Start, row 0) into gameplay for the
// given difficulty (0..3 or 4=Extra) and shot (0..3 teams).
static void M_StartFromTitle(
    M_RECORD *const rec, const bool unlocked [[maybe_unused]],
    const int32_t difficulty, const int32_t shot)
{
    if (difficulty == DIFFICULTY_EXTRA) {
        // Row 1 is Extra Start when unlocked.
        M_Tap(rec, BUTTONS_MASK_down, 2, 18);
        M_Tap(rec, BUTTONS_MASK_shoot, 2, 58);
        // Extra difficulty screen -> confirm.
        M_Tap(rec, BUTTONS_MASK_shoot, 2, 58);
    } else {
        // Row 0 is Game Start.
        M_Tap(rec, BUTTONS_MASK_shoot, 2, 58);
        while (m_LastDiff > difficulty) {
            M_Tap(rec, BUTTONS_MASK_up, 2, 18);
            m_LastDiff--;
        }
        while (m_LastDiff < difficulty) {
            M_Tap(rec, BUTTONS_MASK_down, 2, 18);
            m_LastDiff++;
        }
        M_Tap(rec, BUTTONS_MASK_shoot, 2, 58);
    }
    // Character select defaults to Barrier Team (0); move right to shot.
    for (int32_t s = 0; s < shot; s++) {
        M_Tap(rec, BUTTONS_MASK_right, 2, 18);
    }
    // Single-frame shoot starts Stage 1 on the next tick.
    M_Step(rec, BUTTONS_MASK_shoot);
}

static int32_t m_FlipSlot = 0;

// Flips RNG parity (even <-> odd) deterministically without Demo 0 by playing
// a short Practice Stage 1 on Lunatic, dying out, and saving a replay in a
// fresh slot (Replay_Save draws 3 Random_U16 values). Using a fresh slot each
// call avoids an overwrite-confirmation prompt when the filesystem is writable
// (retail th08.exe / th08native). Starts and ends at Title idle with cursor on
// row 0 (Game Start).
static void M_FlipParity(M_RECORD *const rec, const bool unlocked)
{
    // Navigate from row 0 (Game Start) to Practice Start:
    // unlocked: 0=Start, 1=Extra, 2=Spell Practice, 3=Practice Start;
    // locked:   0=Start, 1=Practice Start.
    const int32_t prac_downs = unlocked ? 3 : 1;
    for (int32_t i = 0; i < prac_downs; i++) {
        M_Tap(rec, BUTTONS_MASK_down, 2, 18);
    }
    M_Tap(rec, BUTTONS_MASK_shoot, 2, 58);
    // Move difficulty cursor to Lunatic (3) from whatever m_LastDiff is.
    while (m_LastDiff < DIFFICULTY_LUNATIC) {
        M_Tap(rec, BUTTONS_MASK_down, 2, 18);
        m_LastDiff++;
    }
    M_Tap(rec, BUTTONS_MASK_shoot, 2, 58);
    // Barrier Team (default) -> Stage 1 (default).
    M_Tap(rec, BUTTONS_MASK_shoot, 2, 58);
    M_Tap(rec, BUTTONS_MASK_shoot, 2, 58);
    // Fly into Stage 1 Lunatic fairies/bullets until Practice game over.
    for (int32_t t = 0; t < 4000 && !Scene_IsOpen(SCENE_SCORE_ENTRY); t++) {
        uint16_t w = 0;
        if (t % 90 < 30) {
            w = BUTTONS_MASK_up;
        } else if (t % 90 < 60) {
            w = BUTTONS_MASK_up | BUTTONS_MASK_left;
        } else {
            w = BUTTONS_MASK_up | BUTTONS_MASK_right;
        }
        M_Step(rec, w);
    }
    // Practice game over opens SCENE_SCORE_ENTRY on Replay Prompt (cursor=Yes).
    // Press shoot -> move down m_FlipSlot times to a fresh slot -> shoot ->
    // type 9 chars ('AAAAAAAA' + End) -> M_SaveReplay calls Replay_Save
    // (3 Random_U16 draws = parity flip!).
    M_StepN(rec, 0, 30);
    M_Tap(rec, BUTTONS_MASK_shoot, 2, 38);
    for (int32_t s = 0; s < m_FlipSlot; s++) {
        M_Tap(rec, BUTTONS_MASK_down, 2, 18);
    }
    m_FlipSlot++;
    for (int32_t k = 0; k < 13 && Scene_IsOpen(SCENE_SCORE_ENTRY); k++) {
        M_Tap(rec, BUTTONS_MASK_shoot, 2, 38);
    }
    // Back out of Practice menu to Title idle.
    for (int32_t k = 0;
         k < 20 && !(Scene_IsOpen(SCENE_TITLE) && Title_IsIdle()); k++) {
        M_StepN(rec, BUTTONS_MASK_bomb, 2);
        for (int32_t w = 0;
             w < 38 && !(Scene_IsOpen(SCENE_TITLE) && Title_IsIdle()); w++) {
            M_Step(rec, 0);
        }
    }
    M_StepN(rec, 0, 20);
    // Return Title cursor from Practice Start back up to Game Start (row 0).
    for (int32_t i = 0; i < prac_downs; i++) {
        M_Tap(rec, BUTTONS_MASK_up, 2, 18);
    }
}

typedef struct {
    bool survived;
    bool ended;
    int32_t deaths;
    int32_t frames;
    uint32_t score;
    int32_t bombs_used;
} M_EVAL;

#if SNAPSHOT_AVAILABLE
static uint32_t M_NextRng(uint32_t *const state)
{
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static M_EVAL M_EvalSegment(
    const uint16_t *const seg, const int32_t seg_len, const int32_t tail_len,
    const REPLAY_STAGE *const rpy6a)
{
    M_EVAL out = { .survived = true };
    int32_t prev_lives = (int32_t)g_Session->player.lives;
    int32_t prev_bombs = (int32_t)g_Session->player.bombs;
    for (int32_t i = 0; i < seg_len + tail_len; i++) {
        uint16_t w = 0;
        if (i < seg_len) {
            w = seg[i];
        } else {
            const int32_t idx = g_Session->run.stage_frames + 1;
            if (rpy6a != nullptr && idx >= 1 && idx < rpy6a->frame_count) {
                w = rpy6a->frames[idx].buttons;
            } else {
                w = BUTTONS_MASK_shoot;
            }
            if (Gui_IsMsgRunning()) {
                w |= BUTTONS_MASK_skip;
            }
        }
        const BUTTONS_SAMPLE in = Buttons_DecodeWord(w);
        if (!g_GameDesc.tick(&in)) {
            out.survived = false;
            break;
        }
        NullHost_EndTick();
        out.frames = i + 1;
        if (Scene_IsOpen(SCENE_ENDING) || g_Session->run.game_cleared) {
            out.ended = true;
            break;
        }
        if (g_Session->run.out_of_lives) {
            out.deaths++;
            out.survived = false;
            break;
        }
        const int32_t lives = (int32_t)g_Session->player.lives;
        if (lives < prev_lives) {
            out.deaths += prev_lives - lives;
            out.survived = false;
            if (i < seg_len) {
                break;
            }
        }
        prev_lives = lives;
        const int32_t bombs = (int32_t)g_Session->player.bombs;
        if (bombs < prev_bombs) {
            out.bombs_used += prev_bombs - bombs;
        }
        prev_bombs = bombs;
    }
    out.score = g_Session->score.value;
    return out;
}

static void M_BuildBotSegment(
    const BOT *const bot, uint32_t *const rng, const bool allow_bomb,
    uint16_t *const seg, const int32_t seg_len)
{
    static const uint32_t dirs[9] = {
        0,
        1u << BOT_ROLE_left,
        1u << BOT_ROLE_right,
        1u << BOT_ROLE_up,
        1u << BOT_ROLE_down,
        (1u << BOT_ROLE_left) | (1u << BOT_ROLE_up),
        (1u << BOT_ROLE_right) | (1u << BOT_ROLE_up),
        (1u << BOT_ROLE_left) | (1u << BOT_ROLE_down),
        (1u << BOT_ROLE_right) | (1u << BOT_ROLE_down),
    };
    int32_t i = 0;
    bool bombed = false;
    while (i < seg_len) {
        uint32_t roles = dirs[M_NextRng(rng) % 9];
        if ((M_NextRng(rng) % 10) < 9) {
            roles |= 1u << BOT_ROLE_shoot;
        }
        if ((M_NextRng(rng) % 4) == 0) {
            roles |= 1u << BOT_ROLE_focus;
        }
        if (allow_bomb && !bombed && i == 0) {
            roles |= 1u << BOT_ROLE_bomb;
            bombed = true;
        }
        int32_t hold = 12 + (int32_t)(M_NextRng(rng) % 34);
        if (i + hold > seg_len) {
            hold = seg_len - i;
        }
        for (int32_t h = 0; h < hold; h++) {
            BUTTONS_SAMPLE sample = {};
            Bot_WriteInput(bot, roles, h, &sample);
            uint16_t w = Buttons_EncodeWord(&sample);
            if (h > 2) {
                w &= (uint16_t)~BUTTONS_MASK_bomb;
            }
            seg[i++] = w;
        }
    }
}

static bool M_BetterEval(const M_EVAL a, const M_EVAL b)
{
    if (a.ended != b.ended) {
        return a.ended;
    }
    if (a.survived != b.survived) {
        return a.survived;
    }
    if (a.deaths != b.deaths) {
        return a.deaths < b.deaths;
    }
    if (a.bombs_used != b.bombs_used) {
        return a.bombs_used < b.bombs_used;
    }
    if (a.frames != b.frames) {
        return a.frames > b.frames;
    }
    return a.score > b.score;
}
#endif

static void M_AnswerContinueYes(M_RECORD *const rec)
{
    M_StepN(rec, 0, 50);
    M_StepN(rec, BUTTONS_MASK_up, 2);
    M_StepN(rec, 0, 10);
    M_StepN(rec, BUTTONS_MASK_shoot, 2);
    for (int32_t k = 0; k < 300 && g_Session->run.out_of_lives; k++) {
        M_Step(rec, 0);
    }
}

static int M_RunEnding(
    const M_MODE mode, const char *const data_dir, const char *const rpy_path,
    const char *const out_path)
{
    RecorderHost_Use();
    NullHost_SetInputSchema(&g_InputSchema);
    if (!Result_Log(NullHost_OpenFiles(data_dir, nullptr), LOG_LEVEL_ERROR)) {
        return 1;
    }
    BOT bot = {};
    if (!Result_Log(
            Bot_Load(&bot, "replay/th08/bot.ini", &g_InputSchema),
            LOG_LEVEL_ERROR)) {
        NullHost_CloseFiles();
        return 1;
    }
    READER reader;
    if (!Result_Log(Reader_OpenFile(&reader, rpy_path), LOG_LEVEL_ERROR)) {
        NullHost_CloseFiles();
        return 1;
    }
    REPLAY_FILE *rpy = nullptr;
    const RESULT load = Replay_Load(&reader, &rpy);
    Reader_Close(&reader);
    if (!Result_Log(load, LOG_LEVEL_ERROR)) {
        NullHost_CloseFiles();
        return 1;
    }

    int32_t first_slot = -1;
    for (int32_t s = 0; s < 9; s++) {
        if (rpy->stages[s] != nullptr) {
            first_slot = s;
            break;
        }
    }
    if (first_slot < 0) {
        fprintf(stderr, "Replay %s has no stages\n", rpy_path);
        Replay_Free(rpy);
        NullHost_CloseFiles();
        return 1;
    }
    const uint16_t target_seed = rpy->stages[first_slot]->rng_seed;
    printf(
        "Replay %s: diff=%d shot=%d first_slot=%d seed=0x%04x lives=%u "
        "bombs=%u f0=0x%04x f1=0x%04x f2=0x%04x\n",
        rpy_path, rpy->difficulty, rpy->shot, first_slot, target_seed,
        rpy->stages[first_slot]->lives, rpy->stages[first_slot]->bombs,
        rpy->stages[first_slot]->frame_count > 0
            ? rpy->stages[first_slot]->frames[0].buttons
            : 0,
        rpy->stages[first_slot]->frame_count > 1
            ? rpy->stages[first_slot]->frames[1].buttons
            : 0,
        rpy->stages[first_slot]->frame_count > 2
            ? rpy->stages[first_slot]->frames[2].buttons
            : 0);
    fflush(stdout);
    // Final A modes play on a fresh save (no Stage 5 route-choice prompt);
    // Final B, Extra, and Bad (6B) unlock via the Score Browser cheat first.
    const bool need_unlock = mode != M_MODE_FINALA && mode != M_MODE_CONTINUE6A;
    const int32_t diff =
        mode == M_MODE_EXTRA ? DIFFICULTY_EXTRA : rpy->difficulty;
    const int32_t shot = rpy->shot;

    // Precompute RNG cycle order to measure exact quit+start delta.
    static uint16_t rng_order[65536];
    static int32_t rng_pos[65536];
    {
        uint16_t cur = 0;
        for (int32_t i = 0; i < 65536; i++) {
            rng_order[i] = cur;
            rng_pos[cur] = i;
            const uint16_t a = (uint16_t)((cur ^ 0x9630) - 0x6553);
            cur = (uint16_t)(((a & 0xc000) >> 14) + (uint16_t)(a * 4));
        }
    }

    const HOOK_SUBSCRIPTION hook = {
        GAME_EVENT_START,
        M_GameStartHook,
        nullptr,
    };
    if (!Result_Log(Hook_SubscribeAll(&hook, 1), LOG_LEVEL_ERROR)
        || !Result_Log(g_GameDesc.init(), LOG_LEVEL_ERROR)) {
        Hook_Clear();
        Replay_Free(rpy);
        NullHost_CloseFiles();
        return 1;
    }

    M_RECORD rec = {};
    // Wait until frame 120 on Title (matches all th08 menu cases, no Demo 0!).
    M_StepN(&rec, 0, 120);
    if (need_unlock) {
        M_UnlockAll(&rec);
    }
    // Check if target_seed has opposite parity to current g_Random->seed.
    // Normal Stage 1 starts + pause/quit all shift RNG by EVEN amounts, so
    // flip parity once via Practice Lunatic Replay_Save (3 Random_U16 draws)
    // when needed!
    if (((rng_pos[target_seed] - rng_pos[g_Random->seed]) & 1) != 0) {
        printf(
            "Flipping RNG parity (cur=0x%04x target=0x%04x)...\n",
            g_Random->seed, target_seed);
        fflush(stdout);
        M_FlipParity(&rec, need_unlock);
        printf(
            "After parity flip: f=%d title_idle=%d seed=0x%04x "
            "parity_diff=%d\n",
            rec.count, Scene_IsOpen(SCENE_TITLE) && Title_IsIdle(),
            g_Random->seed,
            (rng_pos[target_seed] - rng_pos[g_Random->seed]) & 1);
        fflush(stdout);
    }

    // Enter throwaway Normal Barrier Team Stage 1 to align RNG seed.
    M_StartFromTitle(
        &rec, need_unlock, DIFFICULTY_NORMAL, SHOT_TYPE_BARRIER_TEAM);
    for (int32_t w = 0;
         w < 300 && !(Scene_IsOpen(SCENE_GAMEPLAY) && g_Session->run.playing);
         w++) {
        M_Step(&rec, 0);
    }
    printf(
        "After throwaway start: f=%d gameplay=%d playing=%d stage=%d sf=%d "
        "seed=0x%04x\n",
        rec.count, Scene_IsOpen(SCENE_GAMEPLAY), g_Session->run.playing,
        g_Session->run.stage, g_Session->run.stage_frames, g_Random->seed);
    fflush(stdout);

    // Measure exact RNG delta of one quick pause+quit+start cycle (Normal
    // Barrier Team, stopping at sf<=2) AND of pause+quit+real_start.
    int32_t cycle_delta = 82;
    int32_t quit_start_delta = 82;
#if SNAPSHOT_AVAILABLE
    fflush(stdout);
    for (int32_t which = 0; which < 2; which++) {
        int pfd[2];
        if (pipe(pfd) == 0) {
            const pid_t pid = fork();
            if (pid == 0) {
                close(pfd[0]);
                M_RECORD tmp = {};
                // Advance past sf=1..30 so menu press measures steady-state
                // pause+quit+start delta (not the sf=1->2 warmup spike).
                M_StepN(&tmp, 0, 30);
                const uint16_t s0 = g_Random->seed;
                M_Step(&tmp, BUTTONS_MASK_menu);
                M_StepN(&tmp, 0, 20);
                M_Step(&tmp, BUTTONS_MASK_quit);
                for (int32_t w = 0;
                     w < 300 && !(Scene_IsOpen(SCENE_TITLE) && Title_IsIdle());
                     w++) {
                    M_Step(&tmp, 0);
                }
                M_StepN(&tmp, 0, 30);
                if (which == 0) {
                    M_StartFromTitle(
                        &tmp, need_unlock, DIFFICULTY_NORMAL,
                        SHOT_TYPE_BARRIER_TEAM);
                } else {
                    M_StartFromTitle(&tmp, need_unlock, diff, shot);
                }
                for (int32_t w = 0; w < 300
                     && !(Scene_IsOpen(SCENE_GAMEPLAY)
                          && g_Session->run.playing);
                     w++) {
                    M_Step(&tmp, 0);
                }
                const uint16_t s1 =
                    which == 0 ? g_Random->seed : g_Session->run.rng_seed;
                const int32_t d = (rng_pos[s1] - rng_pos[s0] + 65536) % 65536;
                (void)write(pfd[1], &d, sizeof(d));
                close(pfd[1]);
                _exit(0);
            }
            close(pfd[1]);
            int32_t d = 82;
            (void)read(pfd[0], &d, sizeof(d));
            close(pfd[0]);
            waitpid(pid, nullptr, 0);
            if (which == 0) {
                cycle_delta = d;
            } else {
                quit_start_delta = d;
            }
        }
    }
#endif
    const uint16_t pre_target =
        rng_order[(rng_pos[target_seed] - quit_start_delta + 65536) % 65536];
    printf(
        "Aligning seed: target=0x%04x quit_start_delta=%d cycle_delta=%d "
        "pre_target=0x%04x\n",
        target_seed, quit_start_delta, cycle_delta, pre_target);
    fflush(stdout);

    // Measure exact RNG delta of sf=1..30 in Stage 1 (no input) once, so our
    // mod-104 check is exact!
    int32_t warmup_delta = 0;
#if SNAPSHOT_AVAILABLE
    {
        int pfd[2];
        if (pipe(pfd) == 0) {
            const pid_t pid = fork();
            if (pid == 0) {
                close(pfd[0]);
                const uint16_t s0 = g_Random->seed;
                for (int32_t i = 0; i < 30; i++) {
                    const BUTTONS_SAMPLE none_in = {};
                    g_GameDesc.tick(&none_in);
                    NullHost_EndTick();
                }
                const int32_t d =
                    (rng_pos[g_Random->seed] - rng_pos[s0] + 65536) % 65536;
                (void)write(pfd[1], &d, sizeof(d));
                close(pfd[1]);
                _exit(0);
            }
            close(pfd[1]);
            (void)read(pfd[0], &warmup_delta, sizeof(warmup_delta));
            close(pfd[0]);
            waitpid(pid, nullptr, 0);
        }
    }
#endif
    printf(
        "Measured Stage 1 warmup_delta=%d (mod 104 = %d)\n", warmup_delta,
        warmup_delta % 104);
    fflush(stdout);

    // If pre_target is 2 mod 4 away from current seed, cycle_delta (84 = 0
    // mod 4) and Stage 1 idle (+104 = 0 mod 4) can never change (dist & 3).
    // Two Practice Lunatic Replay_Save cycles shift RNG by (odd + odd) = 2 mod
    // 4 (preserving parity). Retry with a slightly different quit delay if
    // the two Practice deaths happened to sum to 0 mod 4.
    for (int32_t nudge = 0; nudge < 6
         && ((rng_pos[pre_target] - rng_pos[g_Random->seed] + 65536) & 3) != 0;
         nudge++) {
        M_Step(&rec, BUTTONS_MASK_menu);
        M_StepN(&rec, 0, 20);
        M_Step(&rec, BUTTONS_MASK_quit);
        while (!(Scene_IsOpen(SCENE_TITLE) && Title_IsIdle())) {
            M_Step(&rec, 0);
        }
        M_StepN(&rec, 0, 30);
        M_FlipParity(&rec, need_unlock);
        if (((rng_pos[pre_target] - rng_pos[g_Random->seed] + 65536) & 1)
            != 0) {
            M_FlipParity(&rec, need_unlock);
        }
        M_StartFromTitle(
            &rec, need_unlock, DIFFICULTY_NORMAL, SHOT_TYPE_BARRIER_TEAM);
        while (!(Scene_IsOpen(SCENE_GAMEPLAY) && g_Session->run.playing)) {
            M_Step(&rec, 0);
        }
        printf(
            "After mod-4 nudge %d: f=%d seed=0x%04x dist_mod4=%d\n", nudge,
            rec.count, g_Random->seed,
            (rng_pos[pre_target] - rng_pos[g_Random->seed] + 65536) & 3);
        fflush(stdout);
    }

    bool aligned = false;
    for (int32_t restarts = 0; restarts < 180 && !aligned; restarts++) {
        const int32_t dist0 =
            (rng_pos[pre_target] - rng_pos[g_Random->seed] + 65536) % 65536;
        if (dist0 >= warmup_delta && dist0 < warmup_delta + 4000
            && (dist0 - warmup_delta) % 104 == 0) {
            for (int32_t i = 0; i < 250; i++) {
                if (g_Random->seed == pre_target
                    && !g_Session->run.out_of_lives) {
                    aligned = true;
                    printf(
                        "Hit pre_target=0x%04x after %d restarts, %d Stage 1 "
                        "frames!\n",
                        pre_target, restarts, i);
                    fflush(stdout);
                    break;
                }
                if (g_Session->run.out_of_lives
                    || !Scene_IsOpen(SCENE_GAMEPLAY)) {
                    break;
                }
                M_Step(&rec, 0);
            }
            if (aligned) {
                break;
            }
        } else if (dist0 >= warmup_delta + 6200 || dist0 < warmup_delta) {
            // Fast-forward in the fairy-free window (sf=1..60, 3536 draws,
            // strictly 0 mod 4) so dist0 lands in [warmup_delta, warmup_delta
            // + 6200) without ever changing (dist0 & 3).
            for (int32_t i = 0; i < 60 && !g_Session->run.out_of_lives; i++) {
                if (g_Random->seed == pre_target) {
                    aligned = true;
                    break;
                }
                M_Step(&rec, 0);
            }
            if (aligned) {
                break;
            }
        }
        M_Step(&rec, BUTTONS_MASK_menu);
        M_StepN(&rec, 0, 20);
        M_Step(&rec, BUTTONS_MASK_quit);
        while (!(Scene_IsOpen(SCENE_TITLE) && Title_IsIdle())) {
            M_Step(&rec, 0);
        }
        M_StepN(&rec, 0, 30);
        M_StartFromTitle(
            &rec, need_unlock, DIFFICULTY_NORMAL, SHOT_TYPE_BARRIER_TEAM);
        while (!(Scene_IsOpen(SCENE_GAMEPLAY) && g_Session->run.playing)) {
            M_Step(&rec, 0);
        }
    }
    if (!aligned) {
        fprintf(stderr, "Failed to align pre_target 0x%04x\n", pre_target);
        Mem_Free(rec.words);
        g_GameDesc.shutdown();
        Hook_Clear();
        Replay_Free(rpy);
        NullHost_CloseFiles();
        return 1;
    }
    // Pause + quit back to Title.
    M_Step(&rec, BUTTONS_MASK_menu);
    M_StepN(&rec, 0, 20);
    M_Step(&rec, BUTTONS_MASK_quit);
    while (!(Scene_IsOpen(SCENE_TITLE) && Title_IsIdle())) {
        M_Step(&rec, 0);
    }
    M_StepN(&rec, 0, 30);

    // Start the REAL run with exact target_seed!
    M_StartFromTitle(&rec, need_unlock, diff, shot);
    // Feed frames[1] while transitioning from Character Select into sf=0 so
    // any button already held on frame 1 (e.g. bomb in Ghost WR) is not seen
    // as a rising edge on sf=1!
    const uint16_t first_word = rpy->stages[first_slot]->frame_count > 1
        ? rpy->stages[first_slot]->frames[1].buttons
        : 0;
    for (int32_t wait = 0;
         !(Scene_IsOpen(SCENE_GAMEPLAY) && g_Session->run.playing)
         && wait < 300;
         wait++) {
        M_Step(&rec, first_word);
    }

    // Phase 2: Play recorded replay inputs stage by stage.
    int32_t stop_at_stage = -1;
    if (mode == M_MODE_BAD) {
        stop_at_stage = STAGE_6B;
    } else if (mode == M_MODE_CONTINUE6A) {
        stop_at_stage = STAGE_6A;
    }
    int32_t cur_stage = -1;
    bool stage_swept = false;
    while (!Scene_IsOpen(SCENE_ENDING) && !Scene_IsOpen(SCENE_SCORE_ENTRY)
           && !g_Session->run.game_cleared && rec.count < 220000) {
        uint16_t w = 0;
        if (Scene_IsOpen(SCENE_GAMEPLAY) && g_Session->run.playing) {
            const int32_t st = g_Session->run.stage;
            const int32_t sf = g_Session->run.stage_frames;
            if (st != cur_stage && sf <= 2) {
                cur_stage = st;
                stage_swept = false;
                const REPLAY_STAGE *rs =
                    (st >= 0 && st < 9) ? rpy->stages[st] : nullptr;
                printf(
                    "STAGE %d f=%d diff=%u (rpy %u) char=%u (rpy %u) "
                    "seed=0x%04x (rpy 0x%04x) lives=%.0f bombs=%.0f score=%u "
                    "f1=0x%04x\n",
                    st, rec.count, g_Session->run.difficulty, rpy->difficulty,
                    g_Session->run.character, rpy->shot,
                    g_Session->run.rng_seed, rs ? rs->rng_seed : 0,
                    g_Session->player.lives, g_Session->player.bombs,
                    g_Session->score.value,
                    (rs && rs->frame_count > 1) ? rs->frames[1].buttons : 0);
                fflush(stdout);
                if (stop_at_stage >= 0 && st == stop_at_stage) {
                    break;
                }
            }
            const int32_t idx = sf + 1;
            if (st == STAGE_5
                && (mode == M_MODE_FINALA || mode == M_MODE_CONTINUE6A)
                && g_Session->run.clear_level != 0 && Gui_IsMsgRunning()) {
                // With M_UnlockAll active, Stage 5 post-boss opens the route
                // choice menu defaulting to Final B (clear_level=1). Tap up to
                // pick Final A (0), then shoot to confirm once the 60-frame
                // minimum wait passes.
                const int32_t ph = sf % 16;
                if (ph < 2) {
                    w = BUTTONS_MASK_up;
                } else if (ph >= 8 && ph < 10) {
                    w = BUTTONS_MASK_shoot;
                }
            } else if (
                st == cur_stage && st >= 0 && st < 9
                && rpy->stages[st] != nullptr) {
                const int32_t fc = rpy->stages[st]->frame_count;
                const bool stage5_ready = st != STAGE_5
                    || (mode != M_MODE_FINALA && mode != M_MODE_CONTINUE6A)
                    || g_Session->run.clear_level == 0;
                if (idx >= 1 && idx < fc) {
                    w = rpy->stages[st]->frames[idx].buttons;
                } else if (idx >= fc && !stage_swept && stage5_ready) {
                    stage_swept = true;
                    int32_t next_st = -1;
                    for (int32_t ns = st + 1; ns < 9; ns++) {
                        if (rpy->stages[ns] != nullptr) {
                            next_st = ns;
                            break;
                        }
                    }
                    if (next_st >= 0) {
                        const uint16_t want = rpy->stages[next_st]->rng_seed;
                        const uint16_t next_f1 =
                            rpy->stages[next_st]->frame_count > 1
                            ? rpy->stages[next_st]->frames[1].buttons
                            : 0;
                        int32_t best_delay = 0;
                        int32_t best_hold = -1;
                        int32_t k_trans = -1;
                        int32_t k_max = 300;
#if SNAPSHOT_AVAILABLE
                        fflush(stdout);
                        {
                            int pfd[2];
                            if (pipe(pfd) == 0) {
                                const pid_t pid = fork();
                                if (pid == 0) {
                                    close(pfd[0]);
                                    int32_t kt = 300;
                                    for (int32_t k = 0; k < 600; k++) {
                                        const BUTTONS_SAMPLE b = {};
                                        g_GameDesc.tick(&b);
                                        NullHost_EndTick();
                                        if (g_Session->run.stage == next_st
                                            && g_Session->run.stage_frames
                                                <= 2) {
                                            kt = k;
                                            break;
                                        }
                                    }
                                    (void)write(pfd[1], &kt, sizeof(kt));
                                    close(pfd[1]);
                                    _exit(0);
                                }
                                close(pfd[1]);
                                (void)read(pfd[0], &k_max, sizeof(k_max));
                                close(pfd[0]);
                                waitpid(pid, nullptr, 0);
                            }
                        }
                        if (k_max < 1) {
                            k_max = 1;
                        }
                        // Pass 1: wait `delay` frames, then hold shoot until
                        // transition. Reaches every integer transition frame
                        // in [k_min, k_max] in O(k_max) forks.
                        for (int32_t delay = 0;
                             delay <= k_max + 2 && best_hold < 0; delay++) {
                            const int32_t hold = k_max + 20;
                            const pid_t pid = fork();
                            if (pid == 0) {
                                for (int32_t k = 0; k <= k_max + 20; k++) {
                                    const uint16_t cw =
                                        (k >= delay && k < delay + hold)
                                        ? BUTTONS_MASK_shoot
                                        : 0;
                                    const BUTTONS_SAMPLE b =
                                        Buttons_DecodeWord(cw);
                                    g_GameDesc.tick(&b);
                                    NullHost_EndTick();
                                    if (g_Session->run.stage == next_st
                                        && g_Session->run.stage_frames <= 2) {
                                        _exit(
                                            g_Session->run.rng_seed == want
                                                ? 0
                                                : 1);
                                    }
                                }
                                _exit(2);
                            }
                            int pst = 0;
                            waitpid(pid, &pst, 0);
                            if (WIFEXITED(pst) && WEXITSTATUS(pst) == 0) {
                                best_delay = delay;
                                best_hold = hold;
                                break;
                            }
                        }
                        // Pass 2: hold shoot from k=0 for `hold` frames.
                        for (int32_t hold = 0;
                             hold <= k_max + 2 && best_hold < 0; hold++) {
                            const pid_t pid = fork();
                            if (pid == 0) {
                                for (int32_t k = 0; k <= k_max + 20; k++) {
                                    const uint16_t cw =
                                        k < hold ? BUTTONS_MASK_shoot : 0;
                                    const BUTTONS_SAMPLE b =
                                        Buttons_DecodeWord(cw);
                                    g_GameDesc.tick(&b);
                                    NullHost_EndTick();
                                    if (g_Session->run.stage == next_st
                                        && g_Session->run.stage_frames <= 2) {
                                        _exit(
                                            g_Session->run.rng_seed == want
                                                ? 0
                                                : 1);
                                    }
                                }
                                _exit(2);
                            }
                            int pst = 0;
                            waitpid(pid, &pst, 0);
                            if (WIFEXITED(pst) && WEXITSTATUS(pst) == 0) {
                                best_delay = 0;
                                best_hold = hold;
                                break;
                            }
                        }
                        if (best_hold >= 0) {
                            int pfd[2];
                            if (pipe(pfd) == 0) {
                                const pid_t pid = fork();
                                if (pid == 0) {
                                    close(pfd[0]);
                                    int32_t kt = -1;
                                    for (int32_t k = 0; k <= k_max + 20; k++) {
                                        const uint16_t cw =
                                            (k >= best_delay
                                             && k < best_delay + best_hold)
                                            ? BUTTONS_MASK_shoot
                                            : 0;
                                        const BUTTONS_SAMPLE b =
                                            Buttons_DecodeWord(cw);
                                        g_GameDesc.tick(&b);
                                        NullHost_EndTick();
                                        if (g_Session->run.stage == next_st
                                            && g_Session->run.stage_frames
                                                <= 2) {
                                            kt = k;
                                            break;
                                        }
                                    }
                                    (void)write(pfd[1], &kt, sizeof(kt));
                                    close(pfd[1]);
                                    _exit(0);
                                }
                                close(pfd[1]);
                                (void)read(pfd[0], &k_trans, sizeof(k_trans));
                                close(pfd[0]);
                                waitpid(pid, nullptr, 0);
                            }
                        }
#endif
                        if (best_hold < 0) {
                            printf(
                                "Stage %d->%d hold sweep missed want=0x%04x "
                                "(k_max=%d sf=%d fc=%d cleared=%d msg=%d), "
                                "using 0\n",
                                st, next_st, want, k_max, sf, fc,
                                g_Session->run.stage_cleared,
                                Gui_IsMsgRunning());
                            fflush(stdout);
                            best_delay = 0;
                            best_hold = 0;
                        } else {
                            printf(
                                "Stage %d->%d hold sweep hit want=0x%04x "
                                "(delay=%d hold=%d k_trans=%d k_max=%d sf=%d "
                                "fc=%d)\n",
                                st, next_st, want, best_delay, best_hold,
                                k_trans, k_max, sf, fc);
                            fflush(stdout);
                        }
                        for (int32_t k = 0; k <= k_max + 20; k++) {
                            uint16_t cw = 0;
                            if (k == k_trans) {
                                cw = next_f1 != 0 ? next_f1 : BUTTONS_MASK_skip;
                                // The original's game manager holds the
                                // loader at its end until shoot or confirm
                                // (mask 0x1001) is pressed; confirm, unused
                                // in play, lets it go in this calc.
                                if (Session_LoadWaitsForPress(next_st)) {
                                    cw |= BUTTONS_MASK_confirm;
                                }
                            } else if (
                                k >= best_delay && k < best_delay + best_hold) {
                                cw = BUTTONS_MASK_shoot;
                            }
                            M_Step(&rec, cw);
                            if (g_Session->run.stage == next_st
                                && g_Session->run.stage_frames <= 2) {
                                break;
                            }
                        }
                        continue;
                    }
                    // Final stage clear: hold shoot to count up quickly.
                    w = BUTTONS_MASK_shoot;
                } else if (Gui_IsMsgRunning()) {
                    w = BUTTONS_MASK_skip;
                } else {
                    w = BUTTONS_MASK_shoot;
                }
            }
        }
        if (!M_Step(&rec, w)) {
            break;
        }
        if (g_Session->run.out_of_lives && mode != M_MODE_BAD
            && mode != M_MODE_CONTINUE6A) {
            printf(
                "UNEXPECTED OUT OF LIVES at f=%d stage=%d sf=%d!\n", rec.count,
                g_Session->run.stage, g_Session->run.stage_frames);
            break;
        }
    }

    // Phase 3a (BAD): Lose all lives in Stage 6B -> immediate Bad Ending!
    if (mode == M_MODE_BAD) {
        printf(
            "Phase 3 (lose lives in 6B for Bad Ending): f=%d lives=%.0f\n",
            rec.count, g_Session->player.lives);
        fflush(stdout);
        int32_t die_t = 0;
        while (!Scene_IsOpen(SCENE_ENDING) && die_t < 15000) {
            uint16_t w = 0;
            if (die_t % 120 < 40) {
                w = BUTTONS_MASK_up;
            } else if (die_t % 120 < 80) {
                w = BUTTONS_MASK_up | BUTTONS_MASK_left;
            } else {
                w = BUTTONS_MASK_up | BUTTONS_MASK_right;
            }
            if (Gui_IsMsgRunning()) {
                w = BUTTONS_MASK_skip;
            }
            M_Step(&rec, w);
            die_t++;
        }
    }

    // Phase 3b (CONTINUE6A): Lose lives in 6A, Continue Yes, bot clears 6A.
    if (mode == M_MODE_CONTINUE6A) {
        printf(
            "Phase 3 (lose lives in 6A): f=%d sf=%d lives=%.0f\n", rec.count,
            g_Session->run.stage_frames, g_Session->player.lives);
        fflush(stdout);
        int32_t die_t = 0;
        while (!g_Session->run.out_of_lives && die_t < 12000) {
            uint16_t w = 0;
            if (die_t % 120 < 40) {
                w = BUTTONS_MASK_up;
            } else if (die_t % 120 < 80) {
                w = BUTTONS_MASK_up | BUTTONS_MASK_left;
            } else {
                w = BUTTONS_MASK_up | BUTTONS_MASK_right;
            }
            if (Gui_IsMsgRunning()) {
                w = BUTTONS_MASK_skip;
            }
            M_Step(&rec, w);
            die_t++;
        }
        M_AnswerContinueYes(&rec);
        printf(
            "Continued at f=%d sf=%d continues=%u lives=%.0f bombs=%.0f\n",
            rec.count, g_Session->run.stage_frames,
            g_Session->stats.continues_used, g_Session->player.lives,
            g_Session->player.bombs);
        fflush(stdout);

        const REPLAY_STAGE *const rpy6a = rpy->stages[STAGE_6A];
        const int32_t seg_len = 90;
#if SNAPSHOT_AVAILABLE
        uint32_t rng = 0x13579bdfu;
        const int32_t tail_len = 120;
#endif
        int32_t seg_idx = 0;
        while (!Scene_IsOpen(SCENE_ENDING) && !g_Session->run.game_cleared
               && rec.count < 160000) {
            if (g_Session->run.out_of_lives) {
                M_AnswerContinueYes(&rec);
                if (g_Session->run.out_of_lives) {
                    break;
                }
                continue;
            }
            if (Gui_IsMsgRunning()) {
                M_Step(&rec, BUTTONS_MASK_skip);
                continue;
            }
            uint16_t best_seg[90];
            const int32_t base_sf = g_Session->run.stage_frames;
            for (int32_t i = 0; i < seg_len; i++) {
                const int32_t idx = base_sf + 1 + i;
                if (rpy6a != nullptr && idx >= 1 && idx < rpy6a->frame_count) {
                    best_seg[i] = rpy6a->frames[idx].buttons;
                } else {
                    best_seg[i] = BUTTONS_MASK_shoot;
                }
            }
#if SNAPSHOT_AVAILABLE
            M_EVAL best_eval = { .survived = false, .deaths = 99 };
            fflush(stdout);
            {
                int pfd[2];
                if (pipe(pfd) == 0) {
                    const pid_t pid = fork();
                    if (pid == 0) {
                        close(pfd[0]);
                        const M_EVAL ev =
                            M_EvalSegment(best_seg, seg_len, tail_len, rpy6a);
                        (void)write(pfd[1], &ev, sizeof(ev));
                        close(pfd[1]);
                        _exit(0);
                    }
                    close(pfd[1]);
                    (void)read(pfd[0], &best_eval, sizeof(best_eval));
                    close(pfd[0]);
                    waitpid(pid, nullptr, 0);
                }
            }
            if (!best_eval.survived && !best_eval.ended) {
                const bool has_bomb = g_Session->player.bombs >= 1.0f;
                const int32_t quiet_n = 24;
                const int32_t total_n = has_bomb ? 40 : 32;
                for (int32_t c = 0; c < total_n; c++) {
                    uint16_t cand[90];
                    M_BuildBotSegment(&bot, &rng, c >= quiet_n, cand, seg_len);
                    M_EVAL ev = { .survived = false, .deaths = 99 };
                    int pfd[2];
                    if (pipe(pfd) == 0) {
                        const pid_t pid = fork();
                        if (pid == 0) {
                            close(pfd[0]);
                            const M_EVAL res =
                                M_EvalSegment(cand, seg_len, tail_len, rpy6a);
                            (void)write(pfd[1], &res, sizeof(res));
                            close(pfd[1]);
                            _exit(0);
                        }
                        close(pfd[1]);
                        (void)read(pfd[0], &ev, sizeof(ev));
                        close(pfd[0]);
                        waitpid(pid, nullptr, 0);
                    }
                    if (M_BetterEval(ev, best_eval)) {
                        best_eval = ev;
                        memcpy(best_seg, cand, sizeof(best_seg));
                        if (best_eval.ended
                            || (best_eval.survived && c < quiet_n)) {
                            break;
                        }
                    }
                }
            }
#endif
            for (int32_t i = 0; i < seg_len; i++) {
                uint16_t w = best_seg[i];
                if (Gui_IsMsgRunning()) {
                    w |= BUTTONS_MASK_skip;
                }
                if (!M_Step(&rec, w)) {
                    break;
                }
                if (Scene_IsOpen(SCENE_ENDING) || g_Session->run.game_cleared
                    || g_Session->run.out_of_lives) {
                    break;
                }
            }
            seg_idx++;
            if (seg_idx % 40 == 0 || Scene_IsOpen(SCENE_ENDING)) {
                printf(
                    "6A seg=%d f=%d sf=%d lives=%.0f bombs=%.0f cont=%u "
                    "ending=%d\n",
                    seg_idx, rec.count, g_Session->run.stage_frames,
                    g_Session->player.lives, g_Session->player.bombs,
                    g_Session->stats.continues_used,
                    Scene_IsOpen(SCENE_ENDING));
                fflush(stdout);
            }
        }
    }

    // Phase 5: Play through Ending + Staff Roll + Score Entry back to Title.
    printf(
        "Phase 5 (Ending): f=%d ending=%d score_entry=%d cleared=%d cont=%u\n",
        rec.count, Scene_IsOpen(SCENE_ENDING), Scene_IsOpen(SCENE_SCORE_ENTRY),
        g_Session->run.game_cleared, g_Session->stats.continues_used);
    fflush(stdout);
    int32_t end_t = 0;
    bool saw_ending = Scene_IsOpen(SCENE_ENDING);
    while (end_t < 30000 && !Scene_IsOpen(SCENE_TITLE)) {
        if (Scene_IsOpen(SCENE_ENDING)) {
            saw_ending = true;
        }
        if (Scene_IsOpen(SCENE_TITLE)) {
            if (Title_IsIdle()) {
                break;
            }
            M_Step(&rec, 0);
            end_t++;
            continue;
        }
        uint16_t w = (end_t % 30 < 2) ? BUTTONS_MASK_shoot : 0;
        if (Scene_IsOpen(SCENE_SCORE_ENTRY)) {
            // menu finishes name entry; right moves Replay Prompt to No;
            // shoot leaves Statistics or confirms No -> returns to Title.
            const int32_t m = end_t % 60;
            w = 0;
            if (m < 2) {
                w = BUTTONS_MASK_menu;
            } else if (m >= 20 && m < 22) {
                w = BUTTONS_MASK_right;
            } else if (m >= 40 && m < 42) {
                w = BUTTONS_MASK_shoot;
            }
        }
        if (!M_Step(&rec, w)) {
            break;
        }
        end_t++;
    }
    printf(
        "Finished ending at f=%d (end_t=%d saw_ending=%d title=%d)\n",
        rec.count, end_t, saw_ending, Scene_IsOpen(SCENE_TITLE));
    // Note: stop cleanly at Title (or 30 idle frames if not splashing).
    for (int32_t i = 0; i < 30 && !Title_IsSplashing(); i++) {
        M_Step(&rec, 0);
    }

    char comment[256];
    snprintf(
        comment, sizeof(comment),
        "live ending script (mode=%d, shot=%d, diff=%d)", (int)mode, shot,
        diff);
    const bool saved =
        Result_Log(M_WriteScript(out_path, &rec, comment), LOG_LEVEL_ERROR);
    if (saved) {
        printf("Wrote %s (%d frames)\n", out_path, rec.count);
    }
    Mem_Free(rec.words);
    g_GameDesc.shutdown();
    Hook_Clear();
    Replay_Free(rpy);
    NullHost_CloseFiles();
    return saved ? 0 : 1;
}

int main(int argc, char **argv)
{
    if (argc == 6 && strcmp(argv[1], "--ending") == 0) {
        M_MODE mode = M_MODE_FINALA;
        if (strcmp(argv[2], "finala") == 0) {
            mode = M_MODE_FINALA;
        } else if (strcmp(argv[2], "finalb") == 0) {
            mode = M_MODE_FINALB;
        } else if (strcmp(argv[2], "extra") == 0) {
            mode = M_MODE_EXTRA;
        } else if (strcmp(argv[2], "bad") == 0) {
            mode = M_MODE_BAD;
        } else if (strcmp(argv[2], "continue6a") == 0) {
            mode = M_MODE_CONTINUE6A;
        } else {
            fprintf(stderr, "unknown --ending mode: %s\n", argv[2]);
            return 2;
        }
        return M_RunEnding(mode, argv[3], argv[4], argv[5]);
    }
    const RECORDER_GAME game = {
        .program = "th08record",
        .input_schema = &g_InputSchema,
        .harness = &g_Th08Harness,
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
