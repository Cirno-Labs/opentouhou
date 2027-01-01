#include "replay/recorder.h"
#include "replay/recorder/host.h"
#include "replay/recorder/session.h"
#include "replay/recorder/snapshot.h"
#include "replay/recorder/steer.h"
#include "replay/recorder/steps.h"
#include "tests/test.h"
#include "tests/test_dir.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/io/file.h"
#include "core/io/path.h"
#include "core/io/reader.h"
#include "core/vfs.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define M_TRAP 10
#define M_TRAP_FRAME 153
#define M_TRAP_END 1000

typedef struct {
    bool shoot;
    bool left;
    bool right;
    bool focus;
} M_INPUT;

#define M_BUTTON(field)                                                        \
    { .type = INPUT_ACTION_BUTTON,                                             \
      .name = #field,                                                          \
      .offset = offsetof(M_INPUT, field) }

static const INPUT_ACTION m_Actions[] = {
    M_BUTTON(shoot),
    M_BUTTON(left),
    M_BUTTON(right),
    M_BUTTON(focus),
};

static const INPUT_SCHEMA m_Schema = {
    .actions = m_Actions,
    .count = ARRAY_SIZE(m_Actions),
    .size = sizeof(M_INPUT),
    .players = 1,
};

// Holds a toy game: the player walks between two walls. It loses a life
// on every 25th frame that it stands on a multiple of 3. With a trap, it
// loses one only at frame m_Spring when it stood at the trap or right of it
// at M_TRAP_FRAME, its score favors the trap, and the game ends at
// M_TRAP_END.
static int32_t m_Trap;
static int32_t m_Spring;
static int32_t m_StartLives;
static int32_t m_Frame;
static int32_t m_X;
static int32_t m_Lives;
static int32_t m_TrapX;
static int32_t m_MostTrapX;
static M_INPUT *m_Saved;
static int32_t m_SavedFrames;
// Counts the sources that the toy game mounts at each start and that are
// still open.
static int32_t m_OpenSources;
static const RECORDER_SESSION *m_Session;
static int32_t m_MostOpenSources;
// Holds the bytes of notes/a.txt among the user files at the last load.
static char m_Note[16];

static bool M_Contains(const VFS_SOURCE *const source, const char *const path)
{
    return false;
}

static RESULT M_Open(
    VFS_SOURCE *const source, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    return FAIL("the toy source has no files");
}

static void M_List(
    const VFS_SOURCE *const source, const char *const dir,
    void (*const visit)(void *user, const char *name), void *const user)
{
}

static void M_Close(VFS_SOURCE *const source)
{
    m_OpenSources--;
}

static const VFS_SOURCE_FUNCS m_SourceFuncs = {
    .contains = M_Contains,
    .open = M_Open,
    .list = M_List,
    .close = M_Close,
};

static VFS_SOURCE m_Source = { .funcs = &m_SourceFuncs, .name = "toy" };

static void M_Reset(void)
{
    m_Frame = 0;
    m_X = 0;
    m_Lives = m_StartLives;
    m_TrapX = 0;
}

static RESULT M_Load(const RECORDER_SESSION *const session)
{
    m_Session = session;
    Vfs_MountSource(Host_GetFiles(), "", &m_Source, 0);
    m_OpenSources++;
    m_MostOpenSources = MAX(m_MostOpenSources, m_OpenSources);
    memset(m_Note, 0, sizeof(m_Note));
    READER note;
    if (Result_Ignore(Vfs_Open(
            Host_GetUserFiles(), "notes/a.txt", VFS_IN_MEMORY, &note))) {
        Reader_ReadBytes(&note, m_Note, MIN(Reader_Size(&note), 15));
        Reader_Close(&note);
    }
    M_Reset();
    return OK;
}

// Starts the run with the lives that the plan sets, at its first frame.
static void M_Start(void)
{
    size_t count = 0;
    const START_VALUE *const starts =
        RecorderSession_GetStarts(m_Session, &count);
    m_StartLives = count > 0 ? (int32_t)starts[0].value : 0;
    m_Lives = m_StartLives;
}

static bool M_Tick(const void *const input)
{
    const M_INPUT *const held = input;
    if (m_Frame == 0 && m_Session != nullptr) {
        M_Start();
    }
    m_X = MAX(-50, MIN(50, m_X + held->right - held->left));
    m_Frame++;
    if (m_Trap == 0) {
        m_Lives -= m_Frame % 25 == 0 && m_X % 3 == 0;
        return true;
    }
    if (m_Frame == M_TRAP_FRAME) {
        m_TrapX = m_X;
        m_MostTrapX = MAX(m_MostTrapX, m_X);
    }
    m_Lives -= m_Frame == m_Spring && m_TrapX >= m_Trap;
    return true;
}

static RECORDER_STATE M_Sample(void)
{
    const int32_t x = m_Trap == 0 ? m_X : MIN(m_X, m_Trap);
    return (RECORDER_STATE) {
        .ended = m_Trap == 0 ? m_Lives < 0 : m_Frame >= M_TRAP_END,
        .setbacks = m_StartLives - m_Lives,
        .score = (RECORDER_SCORE) { .values = { m_Frame, x }, .count = 2 },
    };
}

static RESULT M_Save(
    const char *const path, const void *const inputs, const int32_t frames)
{
    Mem_Free(m_Saved);
    m_Saved = Mem_Dup(inputs, (size_t)frames * sizeof(M_INPUT));
    m_SavedFrames = frames;
    return OK;
}

static void M_Unload(void)
{
    m_Session = nullptr;
}

static const COLUMN m_Starts[] = { { "lives", COLUMN_I32 } };

static const HARNESS_GAME m_Harness = {
    .id = "toy",
    .starts = m_Starts,
    .start_count = ARRAY_SIZE(m_Starts),
};

static const char *const m_Scenes[] = { nullptr, "menu", "play" };

static const RECORDER_VALUE m_Sides[] = {
    { "left", 1 },
    { "right", 2 },
};

static const RECORDER_VALUE m_Lengths[] = {
    { "short", 1 },
    { "long", 5 },
};

static const RECORDER_PARAM m_OpenParams[] = {
    { "hold", nullptr, 0 },
    { "side", m_Sides, ARRAY_SIZE(m_Sides) },
    { "length", m_Lengths, ARRAY_SIZE(m_Lengths) },
};

static const RECORDER_PARAM m_BothParams[] = { { .name = "side" } };

static const RECORDER_EXPANSION m_Expansions[] = {
    {
        .name = "open",
        .params = m_OpenParams,
        .param_count = ARRAY_SIZE(m_OpenParams),
        .body = "tap shoot hold $hold # the script\n"
                "\n"
                "tap right repeat $side hold $length\n",
    },
    RECORDER_EXPANSION_OF(
        "both", m_BothParams, "open 1 $side short\nopen 2 $side long\n"),
    { .name = "ping", .body = "pong\n" },
    { .name = "pong", .body = "tap left\nping\n" },
};

static const GAME_DESC m_Desc = {};

static const RECORDER_GAME m_Game = {
    .program = "toyrecord",
    .input_schema = &m_Schema,
    .harness = &m_Harness,
    .desc = &m_Desc,
    .max_frames = 216000,
    .scenes = m_Scenes,
    .scene_count = ARRAY_SIZE(m_Scenes),
    .expansions = m_Expansions,
    .expansion_count = ARRAY_SIZE(m_Expansions),
    .load = M_Load,
    .tick = M_Tick,
    .sample = M_Sample,
    .save = M_Save,
    .unload = M_Unload,
};

typedef enum {
    M_SEED_NORMAL,
    M_SEED_NO_PROGRESS,
    M_SEED_FAILED_RESTART,
    M_SEED_DEAD_RESTART,
    M_SEED_UNREAD,
    M_SEED_POST_START,
    M_SEED_VARIABLE_COST,
    M_SEED_COST_PLATEAU,
} M_SEED_CONTROL;

static M_SEED_CONTROL m_SeedControl;
static int32_t m_SeedFrame;
static int32_t m_SeedLongestHold;
static int32_t m_SeedRestarts;
static uint16_t m_StageSeed;
static uint16_t m_CurrentSeed;
static bool m_SeedDead;
static bool m_SeedShot;
static FILE *m_SeedProbeLog;

static uint16_t M_SeedPhase(void)
{
    if (m_SeedControl == M_SEED_NO_PROGRESS) {
        return 0;
    }
    return m_SeedControl == M_SEED_POST_START
            || m_SeedControl == M_SEED_VARIABLE_COST
            || m_SeedControl == M_SEED_COST_PLATEAU
        ? 1030
        : 40;
}

static RESULT M_SeedLoad(const RECORDER_SESSION *const session)
{
    m_SeedFrame = 0;
    m_SeedLongestHold = 0;
    m_SeedRestarts = 0;
    m_StageSeed = 0;
    m_CurrentSeed = M_SeedPhase();
    m_SeedDead = false;
    m_SeedShot = false;
    m_SeedProbeLog = nullptr;
    return OK;
}

static void M_SeedUnload(void)
{
}

// The stage draws nothing in its first seven frames. Shooting draws two
// per later frame, other holds four, until its bounded life runs out.
// The post-start control draws two, with one extra on the last safe shot.
// A late-cost control changes the restart's draw count after startup.
static bool M_SeedTick(const void *const input)
{
    const M_INPUT *const held = input;
    m_SeedShot = held->shoot;
    m_SeedFrame++;
    m_SeedLongestHold = MAX(m_SeedLongestHold, m_SeedFrame);
    if (m_SeedControl == M_SEED_UNREAD && m_SeedFrame > 7) {
        _Exit(1);
    }
    if (m_SeedFrame > 7) {
        if (m_SeedControl == M_SEED_COST_PLATEAU) {
            if (held->shoot) {
                m_CurrentSeed += 6;
            } else if (m_SeedFrame == 8) {
                m_CurrentSeed += 516;
            } else if (m_SeedFrame == 9) {
                m_CurrentSeed += 24;
            }
        } else if (m_SeedControl == M_SEED_VARIABLE_COST) {
            m_CurrentSeed += held->shoot ? 4 : 6;
        } else if (m_SeedControl == M_SEED_POST_START) {
            m_CurrentSeed += 2;
            if (held->shoot && m_SeedFrame == 2999) {
                m_CurrentSeed++;
            }
        } else {
            m_CurrentSeed += held->shoot ? 2 : 4;
        }
    }
    const int32_t limit = m_SeedControl == M_SEED_VARIABLE_COST ? 120 : 3000;
    m_SeedDead = m_SeedFrame >= limit;
    return true;
}

static RECORDER_STAGE_STATE M_SeedSample(void)
{
    return (RECORDER_STAGE_STATE) {
        .running = !m_SeedDead,
        .seed = m_StageSeed,
        .out_of_lives = m_SeedDead,
    };
}

static uint16_t M_SeedCurrent(void)
{
    return m_CurrentSeed;
}

static uint16_t M_SeedNext(const uint16_t seed)
{
    return seed + 1;
}

static RESULT M_SeedRestart(RECORDER_SESSION *const session)
{
    if (m_SeedProbeLog != nullptr) {
        FAIL_IF(
            fputc('x', m_SeedProbeLog) == EOF || fflush(m_SeedProbeLog) != 0,
            "the probe counter could not be written");
    }
    if (m_SeedControl == M_SEED_POST_START) {
        FAIL_IF(
            m_SeedRestarts >= 12, "the control stops after twelve restarts");
    } else if (m_SeedControl != M_SEED_NORMAL) {
        FAIL_IF(m_SeedRestarts >= 2, "the control stops after two restarts");
        FAIL_IF(
            m_SeedControl == M_SEED_FAILED_RESTART && m_SeedFrame > 7,
            "the priming restart failed");
    }
    m_SeedRestarts++;
    const bool dead = m_SeedControl == M_SEED_DEAD_RESTART && m_SeedFrame > 7;
    int32_t cost = 82;
    if (m_SeedControl == M_SEED_VARIABLE_COST) {
        cost = m_SeedFrame > 7 ? 24 : 0;
    } else if (m_SeedControl == M_SEED_COST_PLATEAU) {
        cost = m_SeedShot || m_SeedFrame == 8 ? 24 : 0;
    }
    m_StageSeed =
        m_SeedControl == M_SEED_NO_PROGRESS ? 0 : m_CurrentSeed + cost;
    m_CurrentSeed = m_StageSeed + M_SeedPhase();
    m_SeedFrame = 0;
    m_SeedDead = dead;
    return OK;
}

// Fills a result larger than a pipe holds, so the fork writes it in parts.
#define M_LARGE_PROBE_BYTES (256 * 1024)

static void M_ProbeLarge(void *const arg [[maybe_unused]], void *const result)
{
    uint8_t *const bytes = result;
    for (size_t i = 0; i < M_LARGE_PROBE_BYTES; i++) {
        bytes[i] = (uint8_t)(i % 251);
    }
}

TEST(a_probe_returns_a_result_larger_than_a_pipe)
{
    if (!SNAPSHOT_AVAILABLE) {
        TEST_SKIP("probes need fork");
    }
    uint8_t *const result = Mem_AllocArr(M_LARGE_PROBE_BYTES, 1);
    memset(result, 0xff, M_LARGE_PROBE_BYTES);
    CHECK(RecorderSteer_Probe(
        M_ProbeLarge, nullptr, result, M_LARGE_PROBE_BYTES));
    bool same = true;
    for (size_t i = 0; i < M_LARGE_PROBE_BYTES; i++) {
        same = same && result[i] == (uint8_t)(i % 251);
    }
    CHECK(same);
    Mem_Free(result);
}

static RECORDER_SESSION *M_SeedSession(char **const dir)
{
    static const BOT bot = {
        .schema = &m_Schema,
        .roles = { [BOT_ROLE_shoot] = { .frames = { 1 }, .count = 1 } },
    };
    static const RECORDER_REPLAY_HOOKS hooks = {
        .sample = M_SeedSample,
        .rng_seed = M_SeedCurrent,
        .rng_next = M_SeedNext,
        .restart = M_SeedRestart,
    };
    static RECORDER_GAME game;
    game = m_Game;
    game.load = M_SeedLoad;
    game.tick = M_SeedTick;
    game.unload = M_SeedUnload;
    game.replay = &hooks;
    RecorderHost_Use();
    NullHost_SetInputSchema(&m_Schema);
    *dir = TestDir_Prepare("seed_prime");
    const RECORDER_SESSION_FILES files = { .data = *dir, .out = "unused" };
    RECORDER_SESSION *session = nullptr;
    CHECK(Result_Ignore(RecorderSession_Create(&game, &bot, &files, &session)));
    return session;
}

TEST(seed_steering_primes_a_distant_target_with_bounded_live_holds)
{
    if (!SNAPSHOT_AVAILABLE) {
        TEST_SKIP("seed steering needs fork");
    }
    m_SeedControl = M_SEED_NORMAL;
    char *dir;
    RECORDER_SESSION *const session = M_SeedSession(&dir);
    CHECK(Result_Ignore(RecorderSteer_ToSeed(session, 64000)));
    CHECK_EQ_INT(m_StageSeed, 64000);
    CHECK_EQ_INT(m_CurrentSeed, 64040);
    CHECK(m_SeedRestarts <= 8);
    CHECK(m_SeedLongestHold < 3000);
    RecorderSession_Destroy(session);
    Mem_Free(dir);
}

TEST(an_exact_later_hold_precedes_an_earlier_priming_candidate)
{
    if (!SNAPSHOT_AVAILABLE) {
        TEST_SKIP("seed steering needs fork");
    }
    m_SeedControl = M_SEED_NORMAL;
    char *dir;
    RECORDER_SESSION *const session = M_SeedSession(&dir);
    CHECK(Result_Ignore(RecorderSteer_ToSeed(session, 4300)));
    CHECK_EQ_INT(m_StageSeed, 4300);
    CHECK_EQ_INT(m_SeedRestarts, 1);
    RecorderSession_Destroy(session);
    Mem_Free(dir);
}

TEST(seed_priming_accounts_for_draws_after_the_stage_seed)
{
    if (!SNAPSHOT_AVAILABLE) {
        TEST_SKIP("seed steering needs fork");
    }
    m_SeedControl = M_SEED_POST_START;
    char *dir;
    RECORDER_SESSION *const session = M_SeedSession(&dir);
    CHECK(Result_Ignore(RecorderSteer_ToSeed(session, 64000)));
    CHECK_EQ_INT(m_StageSeed, 64000);
    CHECK_EQ_INT(m_CurrentSeed, 65030);
    CHECK(m_SeedRestarts <= 10);
    CHECK(!m_SeedDead);
    RecorderSession_Destroy(session);
    Mem_Free(dir);
}

TEST(seed_steering_learns_costs_after_initial_restart_samples)
{
    if (!SNAPSHOT_AVAILABLE) {
        TEST_SKIP("seed steering needs fork");
    }
    m_SeedControl = M_SEED_VARIABLE_COST;
    char *dir;
    RECORDER_SESSION *const session = M_SeedSession(&dir);
    CHECK(Result_Ignore(RecorderSteer_ToSeed(session, 1594)));
    CHECK_EQ_INT(m_StageSeed, 1594);
    CHECK_EQ_INT(m_CurrentSeed, 2624);
    CHECK_EQ_INT(m_SeedRestarts, 1);
    CHECK(m_SeedLongestHold < 120);
    CHECK(!m_SeedDead);
    RecorderSession_Destroy(session);
    Mem_Free(dir);
}

TEST(discovered_restart_costs_keep_plateau_probes_bounded)
{
    if (!SNAPSHOT_AVAILABLE) {
        TEST_SKIP("seed steering needs fork");
    }
    m_SeedControl = M_SEED_COST_PLATEAU;
    char *dir;
    RECORDER_SESSION *const session = M_SeedSession(&dir);
    char *const path = TestDir_Join(dir, "probes");
    m_SeedProbeLog = fopen(path, "ab");
    CHECK(m_SeedProbeLog != nullptr);
    if (m_SeedProbeLog != nullptr) {
        CHECK(Result_Ignore(RecorderSteer_ToSeed(session, 1594)));
        CHECK_EQ_INT(m_StageSeed, 1594);
        CHECK_EQ_INT(m_SeedRestarts, 1);
        CHECK(fseek(m_SeedProbeLog, 0, SEEK_END) == 0);
        const long probes = ftell(m_SeedProbeLog);
        CHECK(probes > 0 && probes < 400);
        fclose(m_SeedProbeLog);
        m_SeedProbeLog = nullptr;
    }
    RecorderSession_Destroy(session);
    Mem_Free(path);
    Mem_Free(dir);
}

TEST(priming_rejects_nonprogress_failed_dead_and_unread_probes)
{
    if (!SNAPSHOT_AVAILABLE) {
        TEST_SKIP("seed steering needs fork");
    }
    for (M_SEED_CONTROL control = M_SEED_NO_PROGRESS; control <= M_SEED_UNREAD;
         control++) {
        m_SeedControl = control;
        char *dir;
        RECORDER_SESSION *const session = M_SeedSession(&dir);
        CHECK(!Result_Ignore(RecorderSteer_ToSeed(session, 64000)));
        CHECK(m_SeedLongestHold <= 7);
        CHECK_EQ_INT(m_SeedRestarts, 2);
        RecorderSession_Destroy(session);
        Mem_Free(dir);
    }
}

// Records a run of game by a plan whose search step takes the keys and
// goal of search, and returns its inputs and frames.
static M_INPUT *M_Record(
    const char *const name, const RECORDER_GAME *const game,
    const char *const search, int32_t *const frames)
{
    char *const dir = TestDir_Prepare(name);
    char *const ini = TestDir_Join(dir, "bot.ini");
    const char text[] = "[roles]\nshoot = shoot\nleft = left\nright = right\n";
    TestDir_Write(ini, text, sizeof(text) - 1);
    RECORDER_GAME with_ini = *game;
    with_ini.bot_ini = ini;
    char *const plan = Str_Format(
        "game toy\nset lives 2\nenter\ntap shoot hold 3\nsearch %s\nsave "
        "replay\n",
        search);
    const char *const args[] = {
        "toyrecord", "--data", dir, "--out", "unused", "-e", plan,
    };
    CHECK_EQ_INT(Recorder_Main(&with_ini, ARRAY_SIZE(args), (char **)args), 0);
    Mem_Free(plan);
    Mem_Free(ini);
    Mem_Free(dir);
    M_INPUT *const saved = m_Saved;
    *frames = m_SavedFrames;
    m_Saved = nullptr;
    return saved;
}

// Plays inputs on the toy game and returns the lives that it ends with.
static int32_t M_Play(const M_INPUT *const inputs, const int32_t frames)
{
    M_Reset();
    for (int32_t i = 0; i < frames; i++) {
        M_Tick(&inputs[i]);
    }
    return m_Lives;
}

TEST(a_minimized_run_starts_with_the_script_and_loses_every_life)
{
    m_Trap = 0;
    const char *const extra = "minimize yes";
    int32_t frames;
    M_INPUT *const inputs = M_Record("lose", &m_Game, extra, &frames);
    CHECK(inputs[0].shoot && !inputs[0].left && !inputs[0].right);
    CHECK_EQ_INT(M_Play(inputs, frames), -1);
    Mem_Free(inputs);
}

TEST(a_search_gives_the_same_run_each_time)
{
    m_Trap = 0;
    const char *const extra = "until score 300 seed 5";
    int32_t first_frames;
    M_INPUT *const first = M_Record("search_a", &m_Game, extra, &first_frames);
    int32_t second_frames;
    M_INPUT *const second =
        M_Record("search_b", &m_Game, extra, &second_frames);
    CHECK(first_frames >= 300);
    CHECK_EQ_INT(second_frames, first_frames);
    CHECK(memcmp(first, second, (size_t)first_frames * sizeof(M_INPUT)) == 0);
    CHECK_EQ_INT(M_Play(first, first_frames), 2);
    Mem_Free(first);
    Mem_Free(second);
}

TEST(each_start_gets_fresh_files)
{
    m_Trap = 0;
    m_MostOpenSources = 0;
    const char *const extra = "until score 300";
    int32_t frames;
    M_INPUT *const inputs = M_Record("files", &m_Game, extra, &frames);
    CHECK_EQ_INT(m_MostOpenSources, 1);
    CHECK_EQ_INT(m_OpenSources, 0);
    Mem_Free(inputs);
}

TEST(a_search_stops_at_the_frame_cap)
{
    m_Trap = 0;
    RECORDER_GAME game = m_Game;
    game.max_frames = 200;
    int32_t frames;
    M_INPUT *const inputs = M_Record("cap", &game, "", &frames);
    CHECK_EQ_INT(frames, 200);
    CHECK_EQ_INT(M_Play(inputs, frames), 2);
    Mem_Free(inputs);
}

TEST(a_frame_goal_caps_the_committed_run_in_both_search_modes)
{
    m_Trap = 0;
    const char *const searches[] = {
        "until frame 17 seed 5 budget 32",
        "until frame 17 seed 5 budget 32 no-fork yes",
    };
    for (size_t i = 0; i < ARRAY_SIZE(searches); i++) {
        int32_t frames;
        M_INPUT *const inputs =
            M_Record("frame_goal", &m_Game, searches[i], &frames);
        CHECK_EQ_INT(frames, 17);
        CHECK_EQ_INT(m_Frame, 17);
        for (int32_t frame = 0; frame < 3; frame++) {
            CHECK(inputs[frame].shoot);
            CHECK(!inputs[frame].left && !inputs[frame].right);
        }
        CHECK_EQ_INT(M_Play(inputs, frames), 2);
        Mem_Free(inputs);
    }
}

TEST(an_already_reached_frame_goal_keeps_the_existing_prefix)
{
    m_Trap = 0;
    int32_t frames;
    M_INPUT *const inputs = M_Record(
        "reached_frame_goal", &m_Game, "until frame 2 budget 1", &frames);
    CHECK_EQ_INT(frames, 3);
    CHECK_EQ_INT(m_Frame, 3);
    CHECK_EQ_INT(M_Play(inputs, frames), 2);
    Mem_Free(inputs);
}

TEST(an_earlier_game_cap_still_wins_over_the_frame_goal)
{
    m_Trap = 0;
    RECORDER_GAME game = m_Game;
    game.max_frames = 11;
    int32_t frames;
    M_INPUT *const inputs =
        M_Record("earlier_cap", &game, "until frame 17 budget 1", &frames);
    CHECK_EQ_INT(frames, 11);
    CHECK_EQ_INT(m_Frame, 11);
    CHECK_EQ_INT(M_Play(inputs, frames), 2);
    Mem_Free(inputs);
}

TEST(minimizing_never_commits_a_loss_past_its_frame_goal)
{
    m_Trap = 0;
    int32_t frames;
    M_INPUT *const inputs = M_Record(
        "minimize_frame_goal", &m_Game, "until frame 17 minimize yes budget 4",
        &frames);
    // The first possible loss is at frame 25, beyond this goal. No losing
    // segment qualifies, so the existing three-frame prefix is retained.
    CHECK_EQ_INT(frames, 3);
    CHECK_EQ_INT(m_Frame, 3);
    CHECK_EQ_INT(M_Play(inputs, frames), 2);
    Mem_Free(inputs);
}

TEST(a_dead_end_sends_the_search_to_another_branch)
{
    m_Trap = M_TRAP;
    m_Spring = 700;
    m_MostTrapX = -50;
    // Plays every candidate in this process, where m_MostTrapX sees it.
    // The seed picks one where a quiet try crosses safely early, since the
    // default seed's first 4 do not with several independent tails.
    const char *const extra = "no-fork yes seed 8";
    int32_t frames;
    M_INPUT *const inputs = M_Record("trap", &m_Game, extra, &frames);
    CHECK_EQ_INT(frames, M_TRAP_END);
    CHECK_EQ_INT(M_Play(inputs, frames), 2);
    CHECK(m_TrapX < M_TRAP);
    CHECK(m_MostTrapX >= M_TRAP);
    Mem_Free(inputs);
}

TEST(a_search_of_dead_ends_saves_its_best_run)
{
    m_Trap = -50;
    m_Spring = 250;
    int32_t frames;
    M_INPUT *const inputs = M_Record("doom", &m_Game, "", &frames);
    CHECK(frames >= M_TRAP_FRAME && frames < m_Spring);
    CHECK_EQ_INT(M_Play(inputs, frames), 2);
    Mem_Free(inputs);
}

TEST(a_search_past_a_dead_end_gives_the_same_run_each_time)
{
    m_Trap = M_TRAP;
    m_Spring = 700;
    // 100 candidates meet dozens of dead ends. This seed's search never
    // gets past the spring, so it would spend the whole default budget.
    const char *const extra = "seed 7 budget 100";
    int32_t first_frames;
    M_INPUT *const first = M_Record("trap_a", &m_Game, extra, &first_frames);
    int32_t second_frames;
    M_INPUT *const second = M_Record("trap_b", &m_Game, extra, &second_frames);
    CHECK_EQ_INT(second_frames, first_frames);
    CHECK(memcmp(first, second, (size_t)first_frames * sizeof(M_INPUT)) == 0);
    Mem_Free(first);
    Mem_Free(second);
}

TEST(snapshots_give_the_same_run_as_fresh_starts)
{
    m_Trap = M_TRAP;
    m_Spring = 700;
    const char *const forked = "seed 3 budget 100";
    const char *const fresh = "seed 3 budget 100 no-fork yes";
    int32_t first_frames;
    M_INPUT *const first = M_Record("forked", &m_Game, forked, &first_frames);
    int32_t second_frames;
    M_INPUT *const second = M_Record("fresh", &m_Game, fresh, &second_frames);
    CHECK_EQ_INT(second_frames, first_frames);
    CHECK(memcmp(first, second, (size_t)first_frames * sizeof(M_INPUT)) == 0);
    Mem_Free(first);
    Mem_Free(second);
}

TEST(scores_compare_value_by_value)
{
    const RECORDER_SCORE low = { .values = { 1, 9 }, .count = 2 };
    const RECORDER_SCORE high = { .values = { 2, 0 }, .count = 2 };
    const RECORDER_SCORE tie = { .values = { 2, 5 }, .count = 2 };
    CHECK(RecorderScore_Compare(high, low) > 0);
    CHECK(RecorderScore_Compare(low, high) < 0);
    CHECK(RecorderScore_Compare(tie, high) > 0);
    CHECK_EQ_INT(RecorderScore_Compare(high, high), 0);
}

TEST(a_plan_names_the_line_of_its_first_error)
{
    ARENA arena;
    Arena_Create(&arena, "test", 65536);
    const RECORDER_STEP_KIND *const kinds[] = { &g_RecorderEnter };
    RECORDER_PLAN plan;
    CHECK(Result_Ignore(RecorderPlan_Parse(
        "# toy\ngame toy\n\nenter\n", &m_Game, nullptr, kinds, 1, &arena,
        &plan)));
    CHECK_EQ_INT(plan.step_count, 1);
    CHECK_EQ_INT(plan.steps[0].line, 4);
    CHECK(!Result_Ignore(RecorderPlan_Parse(
        "game toy\nenter\nfly\n", &m_Game, nullptr, kinds, 1, &arena, &plan)));
    CHECK(!Result_Ignore(RecorderPlan_Parse(
        "game toy lives 2\nenter\n", &m_Game, nullptr, kinds, 1, &arena,
        &plan)));
    CHECK(!Result_Ignore(RecorderPlan_Parse(
        "game toy\nenter now\n", &m_Game, nullptr, kinds, 1, &arena, &plan)));
    Arena_Free(&arena);
}

TEST(a_plan_file_reads_absolute_names_as_they_are)
{
    char *const dir = TestDir_Prepare("plan_files");
    char *const plan_dir = TestDir_Join(dir, "plan");
    char *const beside = TestDir_Join(plan_dir, "beside.txt");
    char *const elsewhere = TestDir_Join(dir, "elsewhere.txt");
    CHECK(Result_Ignore(File_MakeDir(plan_dir)));
    TestDir_Write(beside, "near", 4);
    TestDir_Write(elsewhere, "far", 3);
    CHECK(Path_IsAbsolute(elsewhere));
    const RECORDER_PLAN_FILES files = { .dir = plan_dir };
    const RECORDER_PLAN_STEP step = { .files = &files };
    ARENA arena;
    Arena_Create(&arena, "test", 65536);
    const void *data;
    size_t size;
    CHECK(Result_Ignore(
        RecorderPlan_ReadFile(&step, "beside.txt", &arena, &data, &size)));
    CHECK_EQ_INT((int32_t)size, 4);
    CHECK(memcmp(data, "near", 4) == 0);
    CHECK(Result_Ignore(
        RecorderPlan_ReadFile(&step, elsewhere, &arena, &data, &size)));
    CHECK_EQ_INT((int32_t)size, 3);
    CHECK(memcmp(data, "far", 3) == 0);
    Arena_Free(&arena);
    Mem_Free(elsewhere);
    Mem_Free(beside);
    Mem_Free(plan_dir);
    Mem_Free(dir);
}

TEST(set_takes_the_start_fields_of_the_harness)
{
    ARENA arena;
    Arena_Create(&arena, "test", 65536);
    const RECORDER_STEP_KIND *const kinds[] = { &g_RecorderSet };
    RECORDER_PLAN plan;
    CHECK(Result_Ignore(RecorderPlan_Parse(
        "game toy\nset lives -1\n", &m_Game, nullptr, kinds, 1, &arena,
        &plan)));
    CHECK(!Result_Ignore(RecorderPlan_Parse(
        "game toy\nset bombs 2\n", &m_Game, nullptr, kinds, 1, &arena, &plan)));
    CHECK(!Result_Ignore(RecorderPlan_Parse(
        "game toy\nset lives many\n", &m_Game, nullptr, kinds, 1, &arena,
        &plan)));
    CHECK(!Result_Ignore(RecorderPlan_Parse(
        "game toy\nset\n", &m_Game, nullptr, kinds, 1, &arena, &plan)));
    Arena_Free(&arena);
}

TEST(a_wait_names_a_scene_of_the_game)
{
    ARENA arena;
    Arena_Create(&arena, "test", 65536);
    const RECORDER_STEP_KIND *const kinds[] = { &g_RecorderWait };
    RECORDER_PLAN plan;
    CHECK(Result_Ignore(RecorderPlan_Parse(
        "game toy\nwait until scene play\n", &m_Game, nullptr, kinds, 1, &arena,
        &plan)));
    CHECK_EQ_INT(plan.steps[0].goal.type, RECORDER_GOAL_SCENE);
    CHECK_EQ_INT(plan.steps[0].goal.value, 2);
    CHECK(!Result_Ignore(RecorderPlan_Parse(
        "game toy\nwait until scene pause\n", &m_Game, nullptr, kinds, 1,
        &arena, &plan)));
    Arena_Free(&arena);
}

TEST(an_expansion_gives_the_steps_of_its_body)
{
    ARENA arena;
    Arena_Create(&arena, "test", 65536);
    const RECORDER_STEP_KIND *const kinds[] = { &g_RecorderTap };
    RECORDER_PLAN plan;
    CHECK(Result_Ignore(RecorderPlan_Parse(
        "game toy\nopen 3 right long\ntap left\n", &m_Game, nullptr, kinds, 1,
        &arena, &plan)));
    CHECK_EQ_INT(plan.step_count, 3);
    CHECK_EQ_INT(plan.steps[0].line, 2);
    CHECK_EQ_STR(plan.steps[0].keys[0].value, "3");
    CHECK_EQ_INT(plan.steps[1].line, 2);
    CHECK_EQ_STR(RecorderPlan_GetKey(&plan.steps[1], "repeat"), "2");
    CHECK_EQ_STR(RecorderPlan_GetKey(&plan.steps[1], "hold"), "5");
    CHECK_EQ_INT(plan.steps[2].line, 3);
    CHECK(!Result_Ignore(RecorderPlan_Parse(
        "game toy\nopen 3 right\n", &m_Game, nullptr, kinds, 1, &arena,
        &plan)));
    CHECK(!Result_Ignore(RecorderPlan_Parse(
        "game toy\nopen 3 up long\n", &m_Game, nullptr, kinds, 1, &arena,
        &plan)));
    CHECK(!Result_Ignore(RecorderPlan_Parse(
        "game toy\nopen x left long\n", &m_Game, nullptr, kinds, 1, &arena,
        &plan)));
    Arena_Free(&arena);
}

TEST(an_expansion_gives_the_steps_of_the_expansions_it_uses)
{
    ARENA arena;
    Arena_Create(&arena, "test", 65536);
    const RECORDER_STEP_KIND *const kinds[] = { &g_RecorderTap };
    RECORDER_PLAN plan = {};
    CHECK(Result_Ignore(RecorderPlan_Parse(
        "game toy\nboth right\n", &m_Game, nullptr, kinds, 1, &arena, &plan)));
    CHECK_EQ_INT(plan.step_count, 4);
    CHECK_EQ_INT(plan.steps[3].line, 2);
    CHECK_EQ_STR(RecorderPlan_GetKey(&plan.steps[1], "hold"), "1");
    CHECK_EQ_STR(RecorderPlan_GetKey(&plan.steps[3], "hold"), "5");
    const RESULT bad = RecorderPlan_Parse(
        "game toy\n\nboth up\n", &m_Game, nullptr, kinds, 1, &arena, &plan);
    CHECK_EQ_STR(bad.message, "line 3: both: open: side has no up");
    CHECK(!Result_Ignore(bad));
    Arena_Free(&arena);
}

TEST(an_expansion_that_uses_itself_fails_with_its_chain)
{
    ARENA arena;
    Arena_Create(&arena, "test", 65536);
    const RECORDER_STEP_KIND *const kinds[] = { &g_RecorderTap };
    RECORDER_PLAN plan = {};
    const RESULT cycle = RecorderPlan_Parse(
        "game toy\nping\n", &m_Game, nullptr, kinds, 1, &arena, &plan);
    CHECK_EQ_STR(
        cycle.message, "line 2: ping: pong: ping: the expansions loop");
    CHECK(!Result_Ignore(cycle));
    Arena_Free(&arena);
}

static void M_CheckUserFile(const char *const path, const char *const expected)
{
    READER reader;
    const bool opened = Result_Ignore(
        Vfs_Open(Host_GetUserFiles(), path, VFS_IN_MEMORY, &reader));
    CHECK(opened);
    if (!opened) {
        return;
    }
    char text[16] = {};
    CHECK(Reader_Size(&reader) < sizeof(text));
    Reader_ReadBytes(
        &reader, text, MIN(Reader_Size(&reader), sizeof(text) - 1));
    Reader_Close(&reader);
    CHECK_EQ_STR(text, expected);
}

TEST(user_writes_shadow_staged_files_until_the_session_reloads)
{
    char *const dir = TestDir_Prepare("user_writes");
    const BOT bot = { .schema = &m_Schema };
    const RECORDER_SESSION_FILES files = { .data = dir, .out = "unused" };
    RECORDER_SESSION *session = nullptr;
    CHECK(
        Result_Ignore(RecorderSession_Create(&m_Game, &bot, &files, &session)));
    const char staged[] = "staged";
    CHECK(Result_Ignore(RecorderSession_AddFile(
        session, "notes/a.txt", staged, sizeof(staged) - 1)));
    CHECK_EQ_STR(m_Note, staged);
    CHECK(
        Result_Ignore(Vfs_Write(Host_GetUserFiles(), "new.txt", "created", 7)));
    M_CheckUserFile("new.txt", "created");
    CHECK(Result_Ignore(
        Vfs_Write(Host_GetUserFiles(), "notes/a.txt", "first", 5)));
    M_CheckUserFile("notes/a.txt", "first");
    CHECK(Result_Ignore(
        Vfs_Write(Host_GetUserFiles(), "notes/a.txt", "second", 6)));
    M_CheckUserFile("notes/a.txt", "second");
    CHECK(Result_Ignore(RecorderSession_Replay(session)));
    CHECK_EQ_STR(m_Note, staged);
    CHECK(!Vfs_Exists(Host_GetUserFiles(), "new.txt"));
    M_CheckUserFile("notes/a.txt", staged);
    RecorderSession_Destroy(session);
    Mem_Free(dir);
}

TEST(a_file_reaches_the_user_files_before_the_first_frame)
{
    char *const dir = TestDir_Prepare("file");
    char *const ini = TestDir_Join(dir, "bot.ini");
    const char roles[] = "[roles]\nshoot = shoot\n";
    TestDir_Write(ini, roles, sizeof(roles) - 1);
    char *const note = TestDir_Join(dir, "note.txt");
    TestDir_Write(note, "hello", 5);
    RECORDER_GAME game = m_Game;
    game.bot_ini = ini;
    char *const plan =
        Str_Format("game toy\nfile %s as notes/a.txt\nwait 3\n", note);
    const char *const args[] = {
        "toyrecord", "--data", dir, "--out", "unused", "-e", plan,
    };
    CHECK_EQ_INT(Recorder_Main(&game, ARRAY_SIZE(args), (char **)args), 0);
    CHECK_EQ_STR(m_Note, "hello");
    ARENA arena;
    Arena_Create(&arena, "test", 65536);
    const RECORDER_STEP_KIND *const kinds[] = { &g_RecorderFile };
    RECORDER_PLAN parsed = {};
    CHECK(!Result_Ignore(RecorderPlan_Parse(
        "game toy\nfile missing.txt as notes/a.txt\n", &m_Game, nullptr, kinds,
        1, &arena, &parsed)));
    CHECK(!Result_Ignore(RecorderPlan_Parse(
        "game toy\nfile note.txt\n", &m_Game, nullptr, kinds, 1, &arena,
        &parsed)));
    Arena_Free(&arena);
    Mem_Free(plan);
    Mem_Free(note);
    Mem_Free(ini);
    Mem_Free(dir);
}

TEST(a_wait_of_frames_plays_that_many_frames)
{
    char *const dir = TestDir_Prepare("wait");
    char *const ini = TestDir_Join(dir, "bot.ini");
    const char roles[] = "[roles]\nshoot = shoot\n";
    TestDir_Write(ini, roles, sizeof(roles) - 1);
    RECORDER_GAME game = m_Game;
    game.bot_ini = ini;
    const char plan[] =
        "game toy\nwait 4\nenter\nwait 7\nwait 0\nsave replay\n";
    const char *const args[] = {
        "toyrecord", "--data", dir, "--out", "unused", "-e", plan,
    };
    CHECK_EQ_INT(Recorder_Main(&game, ARRAY_SIZE(args), (char **)args), 0);
    CHECK_EQ_INT(m_SavedFrames, 7);
    for (int32_t i = 0; i < m_SavedFrames; i++) {
        CHECK(!m_Saved[i].shoot && !m_Saved[i].left && !m_Saved[i].right);
    }
    Mem_Free(m_Saved);
    m_Saved = nullptr;
    Mem_Free(ini);
    Mem_Free(dir);
}

TEST(a_tap_with_a_goal_taps_up_to_it)
{
    char *const dir = TestDir_Prepare("tap_until");
    char *const ini = TestDir_Join(dir, "bot.ini");
    const char roles[] = "[roles]\nshoot = shoot\n";
    TestDir_Write(ini, roles, sizeof(roles) - 1);
    RECORDER_GAME game = m_Game;
    game.bot_ini = ini;
    const char plan[] =
        "game toy\nenter\ntap shoot until frame 5 hold 1 wait 1\nsave replay\n";
    const char *const args[] = {
        "toyrecord", "--data", dir, "--out", "unused", "-e", plan,
    };
    CHECK_EQ_INT(Recorder_Main(&game, ARRAY_SIZE(args), (char **)args), 0);
    CHECK_EQ_INT(m_SavedFrames, 5);
    for (int32_t i = 0; i < m_SavedFrames; i++) {
        CHECK(m_Saved[i].shoot == (i % 2 == 0));
    }
    Mem_Free(m_Saved);
    m_Saved = nullptr;
    ARENA arena;
    Arena_Create(&arena, "test", 65536);
    const RECORDER_STEP_KIND *const kinds[] = { &g_RecorderTap };
    RECORDER_PLAN parsed = {};
    CHECK(!Result_Ignore(RecorderPlan_Parse(
        "game toy\ntap shoot until frame 5 repeat 2\n", &m_Game, nullptr, kinds,
        1, &arena, &parsed)));
    Arena_Free(&arena);
    Mem_Free(ini);
    Mem_Free(dir);
}

static int32_t M_InputPlan(
    const RECORDER_GAME *const game, const char *const script,
    const char *const plan)
{
    char *const dir = TestDir_Prepare("input");
    char *const ini = TestDir_Join(dir, "bot.ini");
    char *const file = TestDir_Join(dir, "buttons.txt");
    const char roles[] = "[roles]\nshoot = shoot\n";
    TestDir_Write(ini, roles, sizeof(roles) - 1);
    TestDir_Write(file, script, strlen(script));
    RECORDER_GAME with_ini = *game;
    with_ini.bot_ini = ini;
    char *const text = Str_Format("game toy\nenter\n%s\n", plan);
    char *const path = TestDir_Join(dir, "input.plan");
    TestDir_Write(path, text, strlen(text));
    const char *const args[] = {
        "toyrecord", "--data", dir, "--out", "unused", "--plan", path,
    };
    Mem_Free(m_Saved);
    m_Saved = nullptr;
    m_SavedFrames = 0;
    m_Frame = -1;
    m_Trap = 0;
    const int32_t code =
        Recorder_Main(&with_ini, ARRAY_SIZE(args), (char **)args);
    Mem_Free(path);
    Mem_Free(text);
    Mem_Free(file);
    Mem_Free(ini);
    Mem_Free(dir);
    return code;
}

TEST(input_plays_relative_holds_releases_and_initial_neutral)
{
    const char script[] =
        "frames 6\ninput 1 shoot+left\ninput 3 none\n"
        "input 4 right\n";
    CHECK_EQ_INT(
        M_InputPlan(
            &m_Game, script,
            "tap shoot hold 2\ninput buttons.txt\nsave replay"),
        0);
    CHECK_EQ_INT(m_SavedFrames, 8);
    if (m_SavedFrames == 8) {
        for (int32_t i = 0; i < m_SavedFrames; i++) {
            CHECK(m_Saved[i].shoot == (i < 2 || i == 3 || i == 4));
            CHECK(m_Saved[i].left == (i == 3 || i == 4));
            CHECK(m_Saved[i].right == (i >= 6));
        }
    }
    Mem_Free(m_Saved);
    m_Saved = nullptr;
}

TEST(input_maps_schema_names_without_using_harness_masks)
{
    const INPUT_ACTION actions[] = {
        m_Actions[2],
        m_Actions[0],
        m_Actions[1],
        m_Actions[3],
    };
    INPUT_SCHEMA schema = m_Schema;
    schema.actions = actions;
    const BINDING bindings[] = {
        { .name = "shoot", .mask = 1u << 17 },
        { .name = "left", .mask = 1u << 8 },
    };
    HARNESS_GAME harness = m_Harness;
    harness.bindings = bindings;
    harness.binding_count = ARRAY_SIZE(bindings);
    RECORDER_GAME game = m_Game;
    game.harness = &harness;
    game.input_schema = &schema;
    CHECK_EQ_INT(
        M_InputPlan(
            &game, "frames 2\ninput 0 left+shoot\ninput 1 right\n",
            "input buttons.txt\nsave replay"),
        0);
    CHECK_EQ_INT(m_SavedFrames, 2);
    if (m_SavedFrames == 2) {
        CHECK(m_Saved[0].left && m_Saved[0].shoot && !m_Saved[0].right);
        CHECK(!m_Saved[1].left && !m_Saved[1].shoot && m_Saved[1].right);
    }
    Mem_Free(m_Saved);
    m_Saved = nullptr;
}

TEST(input_preserves_focus_only_holds_without_adding_shoot)
{
    CHECK_EQ_INT(
        M_InputPlan(
            &m_Game, "frames 3\ninput 0 focus\ninput 1 none\ninput 2 shoot\n",
            "input buttons.txt\nsave replay"),
        0);
    CHECK_EQ_INT(m_SavedFrames, 3);
    if (m_SavedFrames == 3) {
        CHECK(m_Saved[0].focus && !m_Saved[0].shoot);
        CHECK(!m_Saved[1].focus && !m_Saved[1].shoot);
        CHECK(!m_Saved[2].focus && m_Saved[2].shoot);
    }
    Mem_Free(m_Saved);
    m_Saved = nullptr;
}

TEST(input_checks_goals_within_a_hold_and_keeps_later_steps)
{
    CHECK_EQ_INT(
        M_InputPlan(
            &m_Game, "frames 20\ninput 0 shoot\n",
            "input buttons.txt until score 3\ntap right hold 2\nsave replay"),
        0);
    CHECK_EQ_INT(m_SavedFrames, 5);
    if (m_SavedFrames == 5) {
        for (int32_t i = 0; i < m_SavedFrames; i++) {
            CHECK(m_Saved[i].shoot == (i < 3));
            CHECK(m_Saved[i].right == (i >= 3));
        }
    }
    Mem_Free(m_Saved);
    m_Saved = nullptr;
}

TEST(input_consumes_no_frame_for_an_already_reached_goal)
{
    CHECK_EQ_INT(
        M_InputPlan(
            &m_Game, "frames 20\ninput 0 shoot\n",
            "wait 3\ninput buttons.txt until frame 3\nsave replay"),
        0);
    CHECK_EQ_INT(m_SavedFrames, 3);
    for (int32_t i = 0; i < m_SavedFrames; i++) {
        CHECK(!m_Saved[i].shoot);
    }
    Mem_Free(m_Saved);
    m_Saved = nullptr;
}

static RECORDER_STATE M_InputStage(void)
{
    RECORDER_STATE state = M_Sample();
    state.playing = true;
    state.stage = m_Frame >= 3 ? 1 : 0;
    return state;
}

TEST(input_stops_on_the_frame_that_enters_the_next_stage)
{
    const char *const stages[] = { "1", "2" };
    RECORDER_GAME game = m_Game;
    game.sample = M_InputStage;
    game.stages = stages;
    game.stage_count = ARRAY_SIZE(stages);
    CHECK_EQ_INT(
        M_InputPlan(
            &game, "frames 20\ninput 0 shoot\n",
            "input buttons.txt until stage 2\nsave replay"),
        0);
    CHECK_EQ_INT(m_SavedFrames, 3);
    Mem_Free(m_Saved);
    m_Saved = nullptr;
}

TEST(input_eof_does_not_add_frames_to_reach_a_goal)
{
    CHECK_EQ_INT(
        M_InputPlan(
            &m_Game, "frames 3\ninput 0 shoot\n",
            "input buttons.txt until frame 100\ntap right hold 2\n"
            "save replay"),
        0);
    CHECK_EQ_INT(m_SavedFrames, 5);
    if (m_SavedFrames == 5) {
        CHECK(m_Saved[2].shoot);
        CHECK(m_Saved[3].right && !m_Saved[3].shoot);
    }
    Mem_Free(m_Saved);
    m_Saved = nullptr;
}

TEST(input_keeps_playing_when_the_score_marks_a_run_ended)
{
    CHECK_EQ_INT(
        M_InputPlan(
            &m_Game, "frames 4\ninput 0 right\ninput 2 shoot\n",
            "wait 26\ninput buttons.txt\nsave replay"),
        0);
    CHECK_EQ_INT(m_SavedFrames, 30);
    CHECK(m_Lives < 0);
    if (m_SavedFrames == 30) {
        CHECK(m_Saved[26].right && m_Saved[27].right);
        CHECK(m_Saved[28].shoot && m_Saved[29].shoot);
    }
    Mem_Free(m_Saved);
    m_Saved = nullptr;
}

static bool M_InputQuit(const void *const input)
{
    M_Tick(input);
    return m_Frame < 4;
}

TEST(input_reports_a_quitting_game_and_the_session_frame_cap)
{
    RECORDER_GAME game = m_Game;
    game.tick = M_InputQuit;
    CHECK_EQ_INT(
        M_InputPlan(
            &game, "frames 20\ninput 0 shoot\n",
            "input buttons.txt\nsave replay"),
        1);
    CHECK_EQ_INT(m_Frame, 4);
    CHECK(m_Saved == nullptr);
    game = m_Game;
    game.max_frames = 5;
    CHECK_EQ_INT(
        M_InputPlan(
            &game, "frames 4\ninput 0 shoot\n",
            "wait 3\ninput buttons.txt\nsave replay"),
        1);
    CHECK_EQ_INT(m_Frame, 5);
    CHECK(m_Saved == nullptr);
}

TEST(input_rejects_metadata_unknown_buttons_and_invalid_lengths)
{
    const char *const scripts[] = {
        "frames 4\nstart lives 2\n",
        "frames 4\nbackend clock pinned\n",
        "frames 4\nbackend clock emulated\n",
        "frames 4\nbackend mods repo/patch\n",
        "frames 4\npad 0 none\n",
        "frames 4\nfps 0 none\n",
        "frames 4\ndate 0 none\n",
        "frames 4\nclock 0 1 0\n",
        "frames 4\ninput 0 missing\n",
        "input 0 shoot\n",
        "frames 0\n",
        "frames 216001\n",
        "frames 4294967295\n",
        "frames 4\ninput 4 shoot\n",
        "frames 4\ninput 1 shoot\ninput 0 none\n",
    };
    for (size_t i = 0; i < ARRAY_SIZE(scripts); i++) {
        CHECK_EQ_INT(M_InputPlan(&m_Game, scripts[i], "input buttons.txt"), 1);
        CHECK_EQ_INT(m_Frame, -1);
        CHECK(m_Saved == nullptr);
    }
}

TEST(input_reads_a_plan_attachment_and_retains_error_context)
{
    const char script[] = "frames 2\ninput 0 left\n";
    RECORDER_PLAN_FILE file = { "buttons.txt", script, sizeof(script) - 1 };
    const RECORDER_PLAN_FILES files = {
        .attachments = &file,
        .attachment_count = 1,
        .dir = "missing-directory",
    };
    ARENA arena;
    Arena_Create(&arena, "test", 65536);
    const RECORDER_STEP_KIND *const kinds[] = { &g_RecorderInput };
    RECORDER_PLAN parsed = {};
    CHECK(Result_Ignore(RecorderPlan_Parse(
        "game toy\ninput buttons.txt\n", &m_Game, &files, kinds, 1, &arena,
        &parsed)));
    const char bad[] = "frames 2\ninput 0 missing\n";
    file.data = bad;
    file.size = sizeof(bad) - 1;
    RESULT result = RecorderPlan_Parse(
        "game toy\n\ninput buttons.txt\n", &m_Game, &files, kinds, 1, &arena,
        &parsed);
    CHECK(!IS_OK(result));
    if (!IS_OK(result)) {
        CHECK(strstr(result.message, "line 3") != nullptr);
        CHECK(strstr(result.message, "buttons.txt:2") != nullptr);
    }
    Result_Ignore(result);
    const char embedded[] = "frames 2\n\0backend clock pinned\n";
    file.data = embedded;
    file.size = sizeof(embedded) - 1;
    CHECK(!Result_Ignore(RecorderPlan_Parse(
        "game toy\ninput buttons.txt\n", &m_Game, &files, kinds, 1, &arena,
        &parsed)));
    INPUT_SCHEMA schema = m_Schema;
    schema.count = 33;
    RECORDER_GAME game = m_Game;
    game.input_schema = &schema;
    CHECK(!Result_Ignore(RecorderPlan_Parse(
        "game toy\ninput buttons.txt\n", &game, &files, kinds, 1, &arena,
        &parsed)));
    Arena_Free(&arena);
}

static bool M_TickPair(const void *const input)
{
    const M_INPUT *const players = input;
    CHECK(!players[1].shoot && !players[1].left && !players[1].right);
    return M_Tick(&players[0]);
}

static RESULT M_SavePair(
    const char *const path, const void *const inputs, const int32_t frames)
{
    const M_INPUT *const players = inputs;
    Mem_Free(m_Saved);
    m_Saved = Mem_AllocArrZ((size_t)frames, sizeof(M_INPUT));
    m_SavedFrames = frames;
    for (int32_t i = 0; i < frames; i++) {
        CHECK(
            !players[i * 2 + 1].shoot && !players[i * 2 + 1].left
            && !players[i * 2 + 1].right);
        m_Saved[i] = players[i * 2];
    }
    return OK;
}

TEST(two_player_search_and_replay_export_keep_full_frame_strides)
{
    INPUT_SCHEMA schema = m_Schema;
    schema.players = 2;
    RECORDER_GAME game = m_Game;
    game.input_schema = &schema;
    game.tick = M_TickPair;
    game.save = M_SavePair;
    m_Trap = 0;
    int32_t frames;
    M_INPUT *const saved =
        M_Record("pair", &game, "until score 30 no-fork yes", &frames);
    int32_t control_frames;
    M_INPUT *const control = M_Record(
        "pair_control", &m_Game, "until score 30 no-fork yes", &control_frames);
    CHECK(frames >= 30);
    CHECK_EQ_INT(frames, control_frames);
    CHECK(memcmp(saved, control, (size_t)frames * sizeof(M_INPUT)) == 0);
    Mem_Free(control);
    Mem_Free(saved);
}

static RESULT M_SavePairCase(
    const char *const path, const void *const inputs, const int32_t frames)
{
    // Deliberately distinct P1/P2 presses, including a frame with no P1.
    const M_INPUT pairs[3][2] = {
        { { .shoot = true }, {} },
        { {}, { .shoot = true } },
        { { .left = true }, { .right = true } },
    };
    return RecorderGame_SaveCase(m_Session, path, nullptr, pairs, 3);
}

TEST(case_bindings_read_their_player_without_mirroring_or_skipping_frames)
{
    static const BINDING bindings[] = {
        { .name = "shoot", .action = "shoot", .mask = 1, .player = 0 },
        { .name = "p2shoot", .action = "shoot", .mask = 2, .player = 1 },
        { .name = "left", .action = "left", .mask = 4, .player = 0 },
        { .name = "p2right", .action = "right", .mask = 8, .player = 1 },
    };
    INPUT_SCHEMA schema = m_Schema;
    schema.players = 2;
    HARNESS_GAME harness = m_Harness;
    harness.bindings = bindings;
    harness.binding_count = ARRAY_SIZE(bindings);
    RECORDER_GAME game = m_Game;
    game.input_schema = &schema;
    game.harness = &harness;
    game.tick = M_TickPair;
    game.save = M_SavePairCase;
    char *const dir = TestDir_Prepare("pair_case");
    char *const ini = TestDir_Join(dir, "bot.ini");
    char *const out = TestDir_Join(dir, "input.txt");
    const char roles[] = "[roles]\nshoot = shoot\n";
    TestDir_Write(ini, roles, sizeof(roles) - 1);
    game.bot_ini = ini;
    const char *const args[] = {
        "toyrecord",
        "--data",
        dir,
        "--out",
        out,
        "-e",
        "game toy\nenter\ntap shoot\nsave replay\n",
    };
    CHECK_EQ_INT(Recorder_Main(&game, ARRAY_SIZE(args), (char **)args), 0);
    FILE *const file = fopen(out, "r");
    CHECK(file != nullptr);
    char text[256] = {};
    const size_t count = fread(text, 1, sizeof(text) - 1, file);
    CHECK(count > 0);
    CHECK_EQ_INT(fclose(file), 0);
    CHECK(
        strcmp(
            text,
            "frames 3\ninput 0 shoot\ninput 1 p2shoot\n"
            "input 2 left+p2right\n")
        == 0);
    Mem_Free(out);
    Mem_Free(ini);
    Mem_Free(dir);
}
