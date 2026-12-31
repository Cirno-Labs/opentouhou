#include "tests/host_fake.h"
#include "tests/test.h"
#include "th11/chain.h"
#include "th11/frame_timing.h"
#include "th11/game.h"
#include "th11/game_time.h"
#include "th11/replay.h"
#include "th11/scene.h"
#include "th11/session.h"

#include "core/base/hook.h"
#include "core/base/memory.h"

static uint32_t m_SeenWord;
static char m_Log[8];
static int32_t m_LogLength;

static CHAIN_STATUS M_See(void *const arg)
{
    m_SeenWord = g_Buttons->word;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Log(void *const arg)
{
    m_Log[m_LogLength++] = *(const char *)arg;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Reset(void *const arg)
{
    return CHAIN_RESET;
}

static RESULT M_GameplayBegin(const SCENE scene, const SCENE from)
{
    return OK;
}

static void M_GameplayEnd(const SCENE next)
{
}

static const SCENE_EDGES m_GameplayEdges[SCENE_COUNT] = {
    [SCENE_GAMEPLAY] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_OPEN_PAUSE, .push = SCENE_PAUSE }),
};

static const SCENE_FLOW m_GameplayFlow = {
    .edges = m_GameplayEdges,
    .scene_count = SCENE_COUNT,
    .first = SCENE_GAMEPLAY,
    .begin_scene = M_GameplayBegin,
    .end_scene = M_GameplayEnd,
};

TEST(the_shell_keeps_running_with_no_scene_registered)
{
    FakeHost_Reset();
    CHECK(Result_Ignore(Game_Init()));
    const BUTTONS_SAMPLE input = {};
    CHECK(Game_Tick(&input));
    CHECK(Game_Tick(&input));
    Game_Shutdown();
}

TEST(tick_reads_all_physical_bits_before_other_calcs)
{
    CHECK(Result_Ignore(Game_Init()));
    CHAIN_ELEM elem;
    Chain_InitElem(&elem, M_See, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&elem, 1)));
    const BUTTONS_SAMPLE input = { .focus = true, .cycle_window_size = true };
    CHECK(Game_Tick(&input));
    CHECK_EQ_INT(m_SeenWord, 0x800008);
    Game_Shutdown();
}

TEST(calcs_run_before_draw_and_equal_priorities_add_ahead)
{
    CHECK(Result_Ignore(Game_Init()));
    m_LogLength = 0;
    CHAIN_ELEM first;
    CHAIN_ELEM second;
    CHAIN_ELEM draw;
    Chain_InitElem(&first, M_Log, "1");
    Chain_InitElem(&second, M_Log, "2");
    Chain_InitElem(&draw, M_Log, "d");
    CHECK(Result_Ignore(Chain_AddCalc(&first, 1)));
    CHECK(Result_Ignore(Chain_AddCalc(&second, 1)));
    CHECK(Result_Ignore(Chain_AddDraw(&draw, 1)));
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) {}));
    CHECK_EQ_INT(m_LogLength, 3);
    CHECK_EQ_INT(m_Log[0], '2');
    CHECK_EQ_INT(m_Log[1], '1');
    CHECK_EQ_INT(m_Log[2], 'd');
    Game_Shutdown();
}

TEST(quit_stops_before_drawing)
{
    CHECK(Result_Ignore(Game_Init()));
    m_LogLength = 0;
    CHAIN_ELEM draw;
    Chain_InitElem(&draw, M_Log, "d");
    CHECK(Result_Ignore(Chain_AddDraw(&draw, 1)));
    CHECK(!Game_Tick(&(BUTTONS_SAMPLE) { .quit = true }));
    CHECK_EQ_INT(m_LogLength, 0);
    Game_Shutdown();
}

TEST(reset_restarts_the_chain_and_clears_input_and_slowdown)
{
    CHECK(Result_Ignore(Game_Init()));
    Session_SetCharacter(CHARACTER_MARISA);
    Session_AddScore(1234);
    Session_SetReplay(true);
    GameTime_SlowDown(0.5f);
    CHAIN_ELEM reset;
    Chain_InitElem(&reset, M_Reset, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&reset, 1)));
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) { .shoot = true }));
    CHECK(GameTime_GetSpeed() == 1.0f);
    CHECK_EQ_INT(g_Session->score.value, 0);
    CHECK_EQ_INT(g_Session->run.character, CHARACTER_REIMU);
    CHECK_EQ_INT(g_Session->run.stage, STAGE_1);
    CHECK(!g_Session->run.in_replay);
    CHECK_EQ_INT(g_Buttons->word, 0);
    CHECK_EQ_INT(g_Buttons->pressed, 0);
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) {}));
    Game_Shutdown();
}

TEST(game_time_changes_only_when_requested)
{
    GameTime_Resume();
    CHECK(GameTime_GetSpeed() == 1.0f);
    GameTime_SlowDown(0.125f);
    CHECK(GameTime_GetSpeed() == 0.125f);
    GameTime_Resume();
    CHECK(GameTime_GetSpeed() == 1.0f);
}

static bool m_InCalc;
static int32_t m_LiveCalcs;
static int32_t m_CleanupCalcs;

static void M_CalcStart(void *const arg, void *const data)
{
    m_InCalc = true;
}

static void M_CalcStop(void *const arg, void *const data)
{
    m_InCalc = false;
}

static void M_CountCalc(void *const arg, void *const data)
{
    if (m_InCalc) {
        m_LiveCalcs++;
    } else {
        m_CleanupCalcs++;
    }
}

TEST(calc_scope_excludes_reset_and_shutdown_cleanup)
{
    m_InCalc = false;
    m_LiveCalcs = 0;
    m_CleanupCalcs = 0;
    const HOOK_SUBSCRIPTION hooks[] = {
        { GAME_EVENT_CALC_START, M_CalcStart, nullptr },
        { GAME_EVENT_CALC_END, M_CalcStop, nullptr },
        { CHAIN_EVENT_CALC_END, M_CountCalc, nullptr },
    };
    CHECK(Result_Ignore(Hook_SubscribeAll(hooks, 3)));
    CHECK(Result_Ignore(Game_Init()));
    CHAIN_ELEM reset;
    Chain_InitElem(&reset, M_Reset, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&reset, 1)));
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) {}));
    CHECK_EQ_INT(m_LiveCalcs, 1);
    CHECK_EQ_INT(m_CleanupCalcs, 1);
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) {}));
    CHECK_EQ_INT(m_LiveCalcs, 2);
    Game_Shutdown();
    CHECK_EQ_INT(m_LiveCalcs, 2);
    CHECK_EQ_INT(m_CleanupCalcs, 2);
    CHECK(!m_InCalc);
    Hook_Clear();
}

static bool m_Restarted;

static CHAIN_STATUS M_RestartOnce(void *const arg)
{
    if (!m_Restarted) {
        m_Restarted = true;
        return CHAIN_RESTART;
    }
    return CHAIN_CONTINUE;
}

TEST(chain_restart_ends_each_live_calc_within_one_tick)
{
    m_InCalc = false;
    m_LiveCalcs = 0;
    m_CleanupCalcs = 0;
    m_Restarted = false;
    const HOOK_SUBSCRIPTION hooks[] = {
        { GAME_EVENT_CALC_START, M_CalcStart, nullptr },
        { GAME_EVENT_CALC_END, M_CalcStop, nullptr },
        { CHAIN_EVENT_CALC_END, M_CountCalc, nullptr },
    };
    CHECK(Result_Ignore(Hook_SubscribeAll(hooks, 3)));
    CHECK(Result_Ignore(Game_Init()));
    CHAIN_ELEM restart;
    Chain_InitElem(&restart, M_RestartOnce, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&restart, 1)));
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) {}));
    CHECK(m_Restarted);
    CHECK_EQ_INT(m_LiveCalcs, 2);
    CHECK_EQ_INT(m_CleanupCalcs, 0);
    CHECK(!m_InCalc);
    Game_Shutdown();
    CHECK_EQ_INT(m_LiveCalcs, 2);
    CHECK_EQ_INT(m_CleanupCalcs, 1);
    Hook_Clear();
}

static double m_CalcClock;
static uint32_t m_CalcFrames;
static float m_DrawFps;
static uint32_t m_DrawFrames;

static CHAIN_STATUS M_ObserveTimingCalc(void *const arg)
{
    m_CalcClock = g_FrameTiming->clock_seconds;
    m_CalcFrames = g_FrameTiming->frames;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_ObserveTimingDraw(void *const arg)
{
    m_DrawFps = g_FrameTiming->fps;
    m_DrawFrames = g_FrameTiming->frames;
    return CHAIN_CONTINUE;
}

TEST(tick_latches_process_clock_before_calc_and_settles_after_draw)
{
    FakeHost_Reset();
    CHECK(Result_Ignore(Game_Init()));
    FrameTiming_LatchClock(0, 0);
    FrameTiming_Update(60);
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
    Chain_InitElem(&calc, M_ObserveTimingCalc, nullptr);
    Chain_InitElem(&draw, M_ObserveTimingDraw, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&calc, 1)));
    CHECK(Result_Ignore(Chain_AddDraw(&draw, 100)));
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) {
        .frame_microseconds = UINT64_C(1700000001000000),
        .origin_microseconds = UINT64_C(1700000000000000),
    }));
    CHECK(m_CalcClock == 1);
    CHECK_EQ_INT(m_CalcFrames, 60);
    CHECK(m_DrawFps == 0);
    CHECK_EQ_INT(m_DrawFrames, 60);
    CHECK(g_FrameTiming->fps == 60);
    CHECK_EQ_INT(g_FrameTiming->frames, 1);
    CHECK(g_FrameTiming->elapsed == 0 && g_FrameTiming->limit == 0);
    Game_Shutdown();
}

TEST(quit_latches_clock_without_settling_an_unpresented_frame)
{
    FakeHost_Reset();
    CHECK(Result_Ignore(Game_Init()));
    FrameTiming_LatchClock(0, 0);
    FrameTiming_Update(60);
    CHECK(!Game_Tick(&(BUTTONS_SAMPLE) {
        .frame_microseconds = 2000000,
        .origin_microseconds = 1000000,
        .quit = true,
    }));
    CHECK(g_FrameTiming->clock_seconds == 1);
    CHECK(g_FrameTiming->sample_time == 0 && g_FrameTiming->fps == 0);
    CHECK_EQ_INT(g_FrameTiming->frames, 60);
    Game_Shutdown();
}

TEST(reset_keeps_the_clock_without_settling_an_unpresented_frame)
{
    FakeHost_Reset();
    CHECK(Result_Ignore(Game_Init()));
    FrameTiming_LatchClock(0, 0);
    FrameTiming_Update(60);
    CHAIN_ELEM reset;
    Chain_InitElem(&reset, M_Reset, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&reset, 1)));
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) {
        .frame_microseconds = 2000000,
        .origin_microseconds = 1000000,
    }));
    CHECK(g_FrameTiming->clock_seconds == 1);
    CHECK(g_FrameTiming->sample_time == 0 && g_FrameTiming->fps == 0);
    CHECK_EQ_INT(g_FrameTiming->frames, 0);
    Game_Shutdown();
}

static uint32_t m_TimingFlags;
static int32_t m_TimingClears;

static void M_ClearTimingFlags(const uint32_t mask)
{
    m_TimingFlags &= ~mask;
    m_TimingClears++;
}

TEST(shutdown_detaches_borrowed_gameplay_flags)
{
    FakeHost_Reset();
    CHECK(Result_Ignore(Game_Init()));
    m_TimingClears = 0;
    m_TimingFlags = 0;
    const FRAME_TIMING_GAME game = {
        .flags = &m_TimingFlags,
        .clear_flags = M_ClearTimingFlags,
    };
    CHECK(Result_Ignore(FrameTiming_SetGame(&game)));
    FrameTiming_LatchClock(0, 0);
    FrameTiming_Update(60);
    Game_Shutdown();
    FrameTiming_LatchClock(1000000, 0);
    FrameTiming_Update(1);
    CHECK_EQ_INT(m_TimingClears, 0);
    CHECK(g_FrameTiming->elapsed == 0 && g_FrameTiming->limit == 0);
}

static void M_ContinueReplay(void)
{
    Session_Continue();
}

static void M_GameDeleted(void *const arg)
{
    bool *const deleted = arg;
    *deleted = true;
    CHECK(g_Replay->active);
}

TEST(shutdown_discards_registered_replay_and_detaches_its_borrowed_game)
{
    CHECK(Result_Ignore(Game_Init()));
    uint32_t flags = 0;
    uint32_t input_flags = 0;
    uint8_t config[REPLAY_CONFIG_SIZE] = {};
    const REPLAY_GAME game = {
        .flags = &flags,
        .config = config,
        .input_flags = &input_flags,
        .continue_menu = M_ContinueReplay,
    };
    CHECK(Result_Ignore(Replay_Register(REPLAY_RECORD, nullptr, &game, true)));
    CHECK(g_Replay->active);
    bool deleted = false;
    CHAIN_ELEM gameplay;
    Chain_InitElem(&gameplay, nullptr, &deleted);
    gameplay.deleted = M_GameDeleted;
    CHECK(Result_Ignore(Chain_AddCalc(&gameplay, 10)));
    Game_Shutdown();
    CHECK(deleted);
    CHECK(!g_Replay->active);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(!Result_Ignore(Replay_Save(
        &writer,
        &(REPLAY_SAVE_INFO) { .name = "absent", .continued = false })));
    CHECK_EQ_INT(Writer_Tell(&writer), 0);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    Replay_Discard();
}

TEST(gameplay_and_its_pause_overlay_receive_quit_instead_of_quitting_the_shell)
{
    CHECK(Result_Ignore(Game_Init()));
    Scene_Init(&m_GameplayFlow, &g_HeapAllocator);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    CHAIN_ELEM observer;
    Chain_InitElem(&observer, M_See, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&observer, 9)));
    m_SeenWord = 0;
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) { .quit = true }));
    CHECK_EQ_INT(m_SeenWord, BUTTONS_MASK_quit);
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) {}));
    Scene_Notify(SCENE_EVENT_OPEN_PAUSE);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) { .quit = true }));
    CHECK_EQ_INT(m_SeenWord, BUTTONS_MASK_quit);
    Game_Shutdown();
}
