#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/buttons.h"
#include "th11/chain.h"
#include "th11/data.h"
#include "th11/frame_timing.h"
#include "th11/game.h"
#include "th11/game_time.h"
#include "th11/player/movement.h"
#include "th11/random.h"
#include "th11/render.h"
#include "th11/replay.h"
#include "th11/saves.h"
#include "th11/session.h"
#include "th11/sound.h"

#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/gfx.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/io/file.h"
#include "core/vfs.h"
#include "stg/replay_files.h"

#include <limits.h>
#include <math.h>
#include <string.h>

#ifndef _WIN32
    #include <signal.h>
    #include <sys/resource.h>
#endif

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };
static const uint32_t m_DisplayColors[] = {
    0xff5050ffu,
    0xffa0a0ffu,
    0xffffffffu,
};

static uint32_t m_Flags;
static uint32_t m_InputFlags;
static uint8_t m_Config[REPLAY_CONFIG_SIZE];
static int32_t m_Continues;
static uint32_t m_WordAtContinue;
static PLAYER_MOVEMENT m_Movement;
static SHOT_TYPE m_Shot;
static ANM_VM m_Primary;
static ANM_BUILDER m_Builder;
static char *m_Directory;
static uint64_t m_Seconds;

static void M_Continue(void)
{
    m_Continues++;
    m_WordAtContinue = g_PlayButtons->word;
}

static const REPLAY_GAME m_Game = {
    .flags = &m_Flags,
    .config = m_Config,
    .input_flags = &m_InputFlags,
    .continue_menu = M_Continue,
};

static void M_ClearFlags(const uint32_t mask)
{
    m_Flags &= ~mask;
}

static const FRAME_TIMING_GAME m_TimingGame = {
    .flags = &m_Flags,
    .clear_flags = M_ClearFlags,
};

static uint32_t M_U32(const uint8_t *const data, const size_t at)
{
    return (uint32_t)data[at] | (uint32_t)data[at + 1] << 8
        | (uint32_t)data[at + 2] << 16 | (uint32_t)data[at + 3] << 24;
}

static void M_Put32(uint8_t *const data, const size_t at, const uint32_t value)
{
    for (size_t i = 0; i < 4; i++) {
        data[at + i] = (uint8_t)(value >> (i * 8));
    }
}

static void M_Physical(const uint32_t word)
{
    const BUTTONS_SAMPLE sample = Buttons_DecodeWord(word);
    Buttons_Latch(&sample);
    Buttons_Update();
}

static void M_Rate(const uint32_t frames)
{
    FrameTiming_Update(frames);
    m_Seconds++;
    FrameTiming_LatchClock(m_Seconds * 1000000, 0);
    FrameTiming_Update(0);
}

static void M_InitState(void)
{
    Chain_Init();
    Session_Reset();
    FrameTiming_LatchClock(0, 0);
    FrameTiming_Reset();
    CHECK(Result_Ignore(FrameTiming_SetGame(&m_TimingGame)));
    m_Seconds = 0;
    m_Flags = 0;
    m_InputFlags = 0;
    m_Continues = 0;
    m_WordAtContinue = 0;
    for (int32_t i = 0; i < REPLAY_CONFIG_SIZE; i++) {
        m_Config[i] = (uint8_t)(i * 3 + 1);
    }
    Random_Seed(0x1234);
    Buttons_ClearPlay();
    M_Physical(0);
    M_Physical(0);
    Sound_Reset();
    GameTime_Resume();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
}

static void M_Begin(void)
{
    m_Directory = TestDir_Prepare("replay-runtime");
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
    AnmBuilder_Init(&m_Builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&m_Builder, 1024, 16, "@");
    for (int32_t i = 0; i < 288; i++) {
        AnmBuilder_AddSprite(anm, i, (float)i, 0, 8, 8);
    }
    for (int32_t i = 0; i <= 74; i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        const uint32_t sprite = 0;
        AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite, 1);
        AnmBuilder_Instr(anm, script, 1, 1000, 0, nullptr, 0);
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "player.anm");
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "ascii.anm");
    GfxRecorder_Start();
    CHECK(Result_Ignore(Th11Data_Mount(m_Directory)));
    M_InitState();
    CHECK(Result_Ignore(Anm_Load(PLAYER_ANM_SLOT, "player.anm")));
    memset(&m_Shot, 0, sizeof(m_Shot));
    m_Shot.power_levels = 4;
    m_Shot.power_unit = 100;
    m_Shot.speed = 4;
    m_Shot.speed_focused = 2;
    memset(&m_Primary, 0, sizeof(m_Primary));
    Anm_StartScript(&m_Primary, PLAYER_ANM_SLOT, 0);
    CHECK(
        Result_Ignore(Player_CreateMovement(&m_Movement, &m_Shot, &m_Primary)));
}

static void M_End(void)
{
    Replay_Discard();
    ReplayFiles_Clear();
    Player_DestroyMovement(&m_Movement);
    Player_FreeShotType(&m_Shot);
    Chain_Shutdown();
    Render_Shutdown();
    Anm_Shutdown();
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
    m_Directory = nullptr;
}

static void M_Record(const bool new_run)
{
    CHECK(Result_Ignore(
        Replay_Register(REPLAY_RECORD, nullptr, &m_Game, new_run)));
    CHECK(Result_Ignore(Replay_StartStage(&m_Movement, new_run)));
    Replay_SetPaused(false);
}

static void M_Ticks(const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    }
}

static REPLAY_FILE *M_Save(const char *const path, const bool continued)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(Result_Ignore(Replay_Save(
        &writer,
        &(REPLAY_SAVE_INFO) { .name = "native", .continued = continued })));
    size_t size;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    REPLAY_FILE *file = nullptr;
    CHECK(Result_Ignore(Replay_Load(&reader, &file)));
    Reader_Close(&reader);
    if (path != nullptr) {
        ReplayFiles_Add(path, bytes, size);
    } else {
        Allocator_Free(&g_HeapAllocator, bytes, size);
    }
    return file;
}

static void M_CacheFile(const char *const path, const REPLAY_FILE *const file)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(Result_Ignore(Replay_Write(&writer, file)));
    size_t size;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    ReplayFiles_Add(path, bytes, size);
}

static void M_Play(const char *const path)
{
    Replay_Discard();
    CHECK(Result_Ignore(Replay_Register(REPLAY_PLAY, path, &m_Game, false)));
    CHECK(Result_Ignore(Replay_StartStage(&m_Movement, false)));
    Replay_SetPaused(false);
}

TEST(record_segment_boundaries_and_retained_repeat_saves)
{
    M_Begin();
    M_Rate(60);
    M_Record(true);
    M_Physical(BUTTONS_MASK_shoot);
    M_Ticks(899);
    Replay_PrepareSave(1700000000, 1);
    REPLAY_FILE *const first = M_Save(nullptr, true);
    CHECK(g_Replay->saved);
    CHECK_EQ_INT(first->stages[1].input_count, 900);
    CHECK_EQ_INT(first->stages[1].fps_count, 30);
    CHECK_EQ_INT(M_U32(first->stages[1].record, 4), 900);
    CHECK_EQ_INT(M_U32(first->stages[1].record, 8), 5430);
    CHECK_EQ_INT(first->stages[1].inputs[899 * 6], 255);
    CHECK_EQ_INT(first->date, 1700000000);
    CHECK_EQ_INT(first->last_stage, 8);
    CHECK_EQ_INT(M_U32(first->header, 0xa), 0x100);
    REPLAY_FILE *const second = M_Save(nullptr, true);
    CHECK_EQ_INT(second->body_size, first->body_size);
    CHECK(memcmp(first->body, second->body, first->body_size) == 0);
    Replay_Free(first);
    Replay_Free(second);
    M_End();
}

TEST(multiple_stage_segment_streams_and_fps_order)
{
    M_Begin();
    M_Rate(300);
    M_Record(false);
    M_Physical(BUTTONS_MASK_shoot);
    M_Ticks(900);
    M_Rate(49);
    M_Ticks(1);
    Session_SetStage(2);
    Random_U16();
    CHECK(
        Result_Ignore(Replay_Register(REPLAY_RECORD, nullptr, &m_Game, false)));
    CHECK_EQ_INT(g_Random->generated, 0);
    CHECK(Result_Ignore(Replay_StartStage(&m_Movement, false)));
    Replay_SetPaused(false);
    M_Physical(BUTTONS_MASK_bomb);
    M_Ticks(1);
    Replay_PrepareSave(1700000001, 0);
    REPLAY_FILE *const file = M_Save("roundtrip.rpy", false);
    CHECK_EQ_INT(file->stages[1].input_count, 901);
    CHECK_EQ_INT(file->stages[1].fps_count, 31);
    CHECK_EQ_INT(file->stages[1].fps[0], 255);
    CHECK_EQ_INT(file->stages[1].fps[30], 49);
    CHECK_EQ_INT(file->stages[2].input_count, 1);
    CHECK_EQ_INT(file->stages[2].fps_count, 1);
    CHECK_EQ_INT(M_U32(file->stages[2].record, 0x3c), 0);
    CHECK_EQ_INT(M_U32(file->stages[2].record, 0xc), 0);
    Session_SetStage(1);
    M_Play("roundtrip.rpy");
    M_Physical(BUTTONS_MASK_left);
    M_Ticks(1);
    CHECK_EQ_INT(g_PlayButtons->word, 1);
    CHECK_EQ_INT(g_Buttons->word, BUTTONS_MASK_left);
    CHECK_EQ_INT(g_Replay->fps, 255);
    M_Ticks(899);
    CHECK_EQ_INT(g_Replay->fps, 49);
    M_Ticks(1);
    CHECK_EQ_INT(g_Replay->fps, 49);
    M_Ticks(1);
    CHECK_EQ_INT(g_PlayButtons->word, 0);
    CHECK_EQ_INT(g_Replay->frame, 902);
    Session_SetStage(2);
    CHECK(Result_Ignore(
        Replay_Register(REPLAY_PLAY, "roundtrip.rpy", &m_Game, false)));
    CHECK(Result_Ignore(Replay_StartStage(&m_Movement, false)));
    Replay_SetPaused(false);
    M_Ticks(1);
    CHECK_EQ_INT(g_PlayButtons->word, BUTTONS_MASK_bomb);
    CHECK_EQ_INT(g_Replay->fps, 49);
    Replay_Free(file);
    M_End();
}

TEST(initial_and_subsequent_restore_keep_distinct_counters)
{
    M_Begin();
    SESSION state = *g_Session;
    state.score.value = -123;
    state.player.power = -1;
    state.player.lives = -2;
    state.player.fragments = -3;
    state.player.extends = INT32_MAX;
    state.player.continues = -6;
    state.rank = INT32_MIN;
    state.graze = -7;
    state.point.value = -123456;
    state.run.practice = true;
    Session_Restore(&state);
    M_Record(true);
    M_Physical(0);
    M_Ticks(1);
    Replay_PrepareSave(1700000000, -1);
    REPLAY_FILE *const file = M_Save("state.rpy", false);
    const uint8_t *const record = file->stages[1].record;
    CHECK_EQ_INT(M_U32(record, 0x8c), 1);
    CHECK_EQ_INT(M_U32(record, 0x14), (uint32_t)-1230);
    CHECK_EQ_INT(M_U32(record, 0x88), 19u * 0xdeaddeadu);
    const size_t record_at = (size_t)(record - file->body);
    M_Put32(file->body, record_at + 0x14, 0x40000001);
    M_CacheFile("state.rpy", file);
    CHECK_EQ_INT(file->last_stage, 6);
    CHECK_EQ_INT(file->body[0xa] & 1, 1);
    CHECK(memcmp(file->body + 0x18, m_Config, sizeof(m_Config)) == 0);
    memset(m_Config, 0, sizeof(m_Config));
    M_Play("state.rpy");
    CHECK(g_Replay->practice);
    CHECK(memcmp(file->body + 0x18, m_Config, sizeof(m_Config)) == 0);
    CHECK_EQ_INT(g_Session->score.value, -123);
    CHECK_EQ_INT(g_Session->player.power, -1);
    CHECK_EQ_INT(g_Session->player.lives, -2);
    CHECK_EQ_INT(g_Session->player.fragments, -3);
    CHECK_EQ_INT(g_Session->graze, -7);
    CHECK_EQ_INT(g_Session->rank, INT32_MIN);
    CHECK_EQ_INT(g_Session->player.extends, INT32_MAX);
    CHECK_EQ_INT(g_Session->point.value, 100);
    state = *g_Session;
    state.player.fragments = 4;
    state.graze = 88;
    Session_Restore(&state);
    Random_U16();
    CHECK(Result_Ignore(
        Replay_Register(REPLAY_PLAY, "state.rpy", &m_Game, false)));
    CHECK_EQ_INT(g_Session->player.fragments, 4);
    CHECK_EQ_INT(g_Session->graze, 88);
    CHECK_EQ_INT(g_Random->generated, 0);
    CHECK_EQ_INT(g_Random->seed, 0x1234);
    Replay_Free(file);
    M_End();
}

TEST(start_stage_snapshots_movement_and_extends)
{
    M_Begin();
    Session_SetPower(400);
    Player_SetMovementPosition(&m_Movement, (PLAYER_POINT) { -111, 22222 });
    m_Movement.focused = true;
    m_Movement.mode = 1;
    SESSION state = *g_Session;
    state.player.extends = 5;
    Session_Restore(&state);
    M_Record(false);
    M_Ticks(1);
    Replay_PrepareSave(1700000000, 0);
    REPLAY_FILE *const file = M_Save("movement.rpy", false);
    const uint8_t *const record = file->stages[1].record;
    CHECK_EQ_INT(M_U32(record, 0x20), (uint32_t)-111);
    CHECK_EQ_INT(M_U32(record, 0x24), 22222);
    CHECK_EQ_INT(M_U32(record, 0x2c), 5);
    CHECK_EQ_INT(M_U32(record, 0x30), 1);
    CHECK_EQ_INT(M_U32(record, 0x38), 1);
    Replay_Free(file);
    m_Movement.option_count = 0;
    m_Movement.mode = 0;
    m_Movement.focused = false;
    Player_SetMovementPosition(&m_Movement, (PLAYER_POINT) { 0, 0 });
    M_Play("movement.rpy");
    CHECK_EQ_INT(m_Movement.fixed_pos.x, -111);
    CHECK_EQ_INT(m_Movement.fixed_pos.y, 22222);
    CHECK(m_Movement.pos.x == -111.0f / 128);
    CHECK(m_Movement.focused);
    CHECK_EQ_INT(m_Movement.mode, 1);
    CHECK_EQ_INT(m_Movement.option_count, 4);
    CHECK(Anm_Find(m_Movement.options[0].full_power_vm) != nullptr);
    CHECK(m_Movement.options[0].full_power_vm > m_Movement.options[3].vm);
    M_End();
}

static void M_TakeMovement(void *const arg, void *const data)
{
    *(void **)arg = data;
}

TEST(a_live_stage_takes_the_state_of_a_stage_record)
{
    M_Begin();
    Session_SetPower(400);
    Player_SetMovementPosition(&m_Movement, (PLAYER_POINT) { -111, 22222 });
    m_Movement.focused = true;
    m_Movement.mode = 1;
    SESSION state = *g_Session;
    state.score.value = 160506;
    state.player.lives = 3;
    state.player.continues = 1;
    state.player.extends = 2;
    state.rank = 7;
    state.point.value = 123450;
    Session_Restore(&state);
    const uint16_t seed = g_Random->seed;
    M_Record(false);
    M_Ticks(1);
    Replay_PrepareSave(1700000000, 0);
    REPLAY_FILE *const file = M_Save(nullptr, false);
    Replay_Discard();

    // A live run of the stage stands elsewhere with other counters.
    Session_Reset();
    CHECK(Result_Ignore(Session_SetPowerLimits(300, 100)));
    Random_Seed(0x5678);
    Player_SetMovementPosition(&m_Movement, (PLAYER_POINT) { 0, 0 });
    m_Movement.focused = false;
    m_Movement.mode = 0;
    void *raised = nullptr;
    CHECK(Result_Ignore(
        Hook_Subscribe(REPLAY_EVENT_STAGE_START, M_TakeMovement, &raised)));
    M_Record(false);
    Hook_Unsubscribe(REPLAY_EVENT_STAGE_START, M_TakeMovement, &raised);
    CHECK(raised == &m_Movement);
    (void)Random_U16();
    Replay_PutStage(file, &m_Movement);
    CHECK_EQ_INT(g_Session->score.value, 160506);
    // The power stays within the live run's limit.
    CHECK_EQ_INT(g_Session->player.power, 300);
    CHECK_EQ_INT(g_Session->player.lives, 3);
    CHECK_EQ_INT(g_Session->player.continues, 1);
    CHECK_EQ_INT(g_Session->player.extends, 2);
    CHECK_EQ_INT(g_Session->rank, 7);
    CHECK_EQ_INT(g_Session->point.value, 123000);
    CHECK_EQ_INT(g_Random->seed, seed);
    CHECK_EQ_INT(g_Random->generated, 0);
    CHECK_EQ_INT(m_Movement.fixed_pos.x, -111);
    CHECK_EQ_INT(m_Movement.fixed_pos.y, 22222);
    CHECK(m_Movement.focused);
    CHECK_EQ_INT(m_Movement.mode, 1);
    // The run stays live.
    CHECK(g_Replay->active);
    CHECK_EQ_INT(g_Replay->mode, REPLAY_RECORD);

    // A file without the session's stage changes nothing.
    Session_SetStage(STAGE_2);
    state = *g_Session;
    state.score.value = 5;
    Session_Restore(&state);
    Replay_PutStage(file, &m_Movement);
    CHECK_EQ_INT(g_Session->score.value, 5);
    Replay_Free(file);
    M_End();
}

TEST(stage_records_show_only_while_their_stage_runs)
{
    M_Begin();
    CHECK(Replay_GetRecordingStage() == nullptr);
    CHECK(Replay_GetReplayedStage() == nullptr);
    M_Record(false);
    uint8_t *const recording = Replay_GetRecordingStage();
    CHECK(recording != nullptr);
    CHECK(Replay_GetReplayedStage() == nullptr);
    recording[0x40] = 0x5a;
    M_Ticks(1);
    Replay_PrepareSave(1700000000, 0);
    Replay_Free(M_Save("records.rpy", false));
    Replay_Discard();
    CHECK(Replay_GetRecordingStage() == nullptr);
    CHECK(Result_Ignore(
        Replay_Register(REPLAY_PLAY, "records.rpy", &m_Game, false)));
    CHECK(Replay_GetReplayedStage() == nullptr);
    CHECK(Result_Ignore(Replay_StartStage(&m_Movement, false)));
    const uint8_t *const replayed = Replay_GetReplayedStage();
    CHECK(replayed != nullptr);
    CHECK_EQ_INT(replayed[0x40], 0x5a);
    CHECK(Replay_GetRecordingStage() == nullptr);
    M_End();
}

TEST(transactional_registration_and_detached_game_gates)
{
    M_Begin();
    const REPLAY_GAME incomplete = { .flags = &m_Flags };
    CHECK(!Result_Ignore(
        Replay_Register(REPLAY_RECORD, nullptr, &incomplete, true)));
    CHECK(!g_Replay->active);
    Session_SetStage(8);
    CHECK(
        !Result_Ignore(Replay_Register(REPLAY_RECORD, nullptr, &m_Game, true)));
    Session_SetStage(1);
    CHECK(!Result_Ignore(Replay_Register(REPLAY_PLAY, nullptr, &m_Game, true)));
    CHECK(!Result_Ignore(
        Replay_Register(REPLAY_PLAY, "missing.rpy", &m_Game, true)));
    CHECK(!g_Replay->active);
    M_Record(true);
    M_Physical(1);
    M_Ticks(1);
    Replay_PrepareSave(1700000000, 0);
    REPLAY_FILE *const stored = M_Save(nullptr, false);
    const REPLAY before = *g_Replay;
    const SESSION session = *g_Session;
    CHECK(!Result_Ignore(Replay_Register(REPLAY_PLAY, "x", &m_Game, false)));
    CHECK(!Result_Ignore(Replay_SetGame(&incomplete)));
    CHECK(memcmp(&before, g_Replay, sizeof(before)) == 0);
    CHECK(memcmp(&session, g_Session, sizeof(session)) == 0);
    REPLAY_FILE *const unchanged = M_Save(nullptr, false);
    CHECK_EQ_INT(unchanged->body_size, stored->body_size);
    CHECK(memcmp(unchanged->body, stored->body, stored->body_size) == 0);
    Replay_Free(unchanged);
    Replay_Free(stored);
    CHECK(Result_Ignore(Replay_SetGame(nullptr)));
    const BUTTONS buttons = *g_PlayButtons;
    M_Physical(2);
    M_Ticks(3);
    CHECK(memcmp(&buttons, g_PlayButtons, sizeof(buttons)) == 0);
    CHECK_EQ_INT(g_Replay->frame, 1);
    CHECK(Result_Ignore(Replay_SetGame(&m_Game)));
    M_Ticks(1);
    CHECK_EQ_INT(g_PlayButtons->word, 2);
    Replay_SetPaused(true);
    M_Ticks(1);
    CHECK_EQ_INT(g_Replay->frame, 2);
    Replay_SetAuxiliaryEnabled(true);
    M_Ticks(1);
    CHECK_EQ_INT(g_Replay->frame, 2);
    Replay_SetPaused(false);
    Replay_StopRecording();
    M_Ticks(1);
    CHECK_EQ_INT(g_Replay->frame, 2);
    Chain_Shutdown();
    CHECK(!g_Replay->active);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(!Result_Ignore(Replay_Save(
        &writer,
        &(REPLAY_SAVE_INFO) { .name = "absent", .continued = false })));
    CHECK_EQ_INT(Writer_Tell(&writer), 0);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    Replay_Discard();
    M_End();
}

TEST(playback_stage_absence_sentinel_publication_and_retained_counters)
{
    M_Begin();
    M_Record(false);
    M_Physical(1);
    M_Ticks(1);
    Replay_PrepareSave(1700000000, 0);
    Replay_Free(M_Save("sentinel.rpy", true));
    Replay_Discard();
    Buttons_ClearPlay();
    M_Physical(2);
    for (int32_t i = 0; i < 26; i++) {
        Buttons_TakeLive(false);
    }
    const BUTTONS before = *g_PlayButtons;
    CHECK(Result_Ignore(
        Replay_Register(REPLAY_PLAY, "sentinel.rpy", &m_Game, false)));
    CHECK_EQ_INT(g_Replay->stage, -1);
    M_Ticks(1);
    CHECK_EQ_INT(g_Replay->frame, 1);
    CHECK_EQ_INT(g_PlayButtons->word, 0);
    CHECK_EQ_INT(g_PlayButtons->previous_word, before.previous_word);
    CHECK_EQ_INT(g_PlayButtons->held_frames[1], before.held_frames[1]);
    CHECK_EQ_INT(g_PlayButtons->repeated, before.repeated);
    CHECK(Result_Ignore(Replay_StartStage(&m_Movement, false)));
    Replay_SetPaused(false);
    M_Ticks(1);
    CHECK_EQ_INT(g_PlayButtons->word, 1);
    CHECK_EQ_INT(g_PlayButtons->pressed, 1);
    CHECK_EQ_INT(g_PlayButtons->repeated, before.repeated);
    CHECK_EQ_INT(g_PlayButtons->held_frames[1], before.held_frames[1]);
    M_Ticks(1);
    CHECK_EQ_INT(m_Continues, 1);
    CHECK_EQ_INT(m_WordAtContinue, 1);
    CHECK_EQ_INT(g_PlayButtons->word, 0xffff);
    CHECK_EQ_INT(g_PlayButtons->pressed, 0xffff);
    CHECK_EQ_INT(g_PlayButtons->released, 0xffff);
    CHECK_EQ_INT(g_Replay->fps, 0);
    M_Ticks(2);
    CHECK_EQ_INT(g_PlayButtons->word, 0);
    CHECK_EQ_INT(g_Replay->frame, 4);
    M_End();
}

TEST(skip_six_restarts_and_draw_thresholds)
{
    M_Begin();
    M_Record(false);
    for (int32_t i = 0; i < 4; i++) {
        M_Rate(i == 0 ? 29 : i == 1 ? 30 : i == 2 ? 49 : 50);
        M_Ticks(30);
    }
    Replay_PrepareSave(1700000000, 0);
    Replay_Free(M_Save("display.rpy", false));
    M_Play("display.rpy");
    M_Physical(BUTTONS_MASK_skip);
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    CHECK_EQ_INT(g_Replay->frame, 6);
    CHECK_EQ_INT(g_Replay->fps, 30);
    M_Physical(0);
    m_Flags = 4;
    const int32_t before = g_AsciiText->string_count;
    Chain_RunDraw();
    CHECK_EQ_INT(g_AsciiText->string_count, before);
    m_Flags = 0;
    Chain_RunDraw();
    CHECK_EQ_INT(g_AsciiText->string_count, before + 1);
    const ASCII_STRING *text = &g_AsciiText->strings[before];
    CHECK_EQ_STR(text->text, " 30");
    CHECK_EQ_INT(text->color, 0xffa0a0ffu);
    CHECK(text->pos.x == 383 && text->pos.y == 450 && text->pos.z == 0);
    CHECK_EQ_INT(g_AsciiText->color, 0xffffffffu);
    M_Ticks(25);
    CHECK_EQ_INT(g_Replay->fps, 30);
    M_Ticks(1);
    CHECK_EQ_INT(g_Replay->fps, 49);
    M_Ticks(30);
    CHECK_EQ_INT(g_Replay->fps, 50);
    Chain_RunDraw();
    CHECK_EQ_INT(g_AsciiText->strings[before + 1].color, 0xffffffffu);
    M_Play("display.rpy");
    M_Ticks(1);
    CHECK_EQ_INT(g_Replay->fps, 29);
    Chain_RunDraw();
    CHECK_EQ_INT(g_AsciiText->strings[before + 2].color, 0xff5050ffu);
    M_End();
}

TEST(the_rate_hides_while_the_auxiliary_is_off)
{
    M_Begin();
    M_Record(false);
    M_Ticks(30);
    Replay_PrepareSave(1700000000, 0);
    Replay_Free(M_Save("auxiliary.rpy", false));
    M_Play("auxiliary.rpy");
    M_Ticks(1);
    Replay_SetAuxiliaryEnabled(false);
    const int32_t before = g_AsciiText->string_count;
    Chain_RunDraw();
    CHECK_EQ_INT(g_AsciiText->string_count, before);
    Replay_SetAuxiliaryEnabled(true);
    Chain_RunDraw();
    CHECK_EQ_INT(g_AsciiText->string_count, before + 1);
    M_End();
}

TEST(a_step_takes_one_input_unless_paused)
{
    M_Begin();
    Replay_Step();
    CHECK(!g_Replay->active);
    M_Record(false);
    M_Physical(2);
    Replay_Step();
    CHECK_EQ_INT(g_Replay->frame, 1);
    CHECK_EQ_INT(g_PlayButtons->word, 2);
    Replay_SetPaused(true);
    Replay_Step();
    CHECK_EQ_INT(g_Replay->frame, 1);
    M_End();
}

TEST(live_runtime_auto_focus_flags_and_zero_limit_slowdown)
{
    M_Begin();
    M_Record(false);
    M_Physical(1);
    M_Ticks(8);
    CHECK_EQ_INT(g_PlayButtons->word, 1);
    m_InputFlags = 0x200;
    M_Ticks(8);
    CHECK_EQ_INT(g_PlayButtons->word, 9);
    CHECK_EQ_INT(g_Buttons->word, 1);
    m_InputFlags = 0;
    M_Ticks(1);
    CHECK_EQ_INT(g_PlayButtons->word, 1);
    Replay_PrepareSave(1700000000, 0);
    REPLAY_FILE *const file = M_Save(nullptr, false);
    CHECK(isnan(file->slowdown));
    CHECK_EQ_INT(file->stages[1].input_count, 17);
    Replay_Free(file);
    M_End();
}

TEST(first_failed_save_preserves_sentinel_and_saved_order)
{
    M_Begin();
    M_Record(false);
    M_Ticks(900);
    Replay_PrepareSave(1700000000, 0);
#ifdef _WIN32
    M_End();
    TEST_SKIP("requires the POSIX file-size limit");
#else
    char *const path = Str_Format("%s/failure.rpy", m_Directory);
    WRITER failed;
    CHECK(Result_Ignore(Writer_OpenFile(&failed, path)));
    Mem_Free(path);
    uint8_t padding[65536] = {};
    Writer_WriteBytes(&failed, padding, sizeof(padding));
    struct rlimit old_limit;
    CHECK_EQ_INT(getrlimit(RLIMIT_FSIZE, &old_limit), 0);
    const struct rlimit limit = {
        .rlim_cur = 0,
        .rlim_max = old_limit.rlim_max,
    };
    void (*const old_handler)(int) = signal(SIGXFSZ, SIG_IGN);
    CHECK_EQ_INT(setrlimit(RLIMIT_FSIZE, &limit), 0);
    const RESULT result = Replay_Save(
        &failed, &(REPLAY_SAVE_INFO) { .name = "failure", .continued = true });
    CHECK_EQ_INT(setrlimit(RLIMIT_FSIZE, &old_limit), 0);
    signal(SIGXFSZ, old_handler);
    CHECK(!Result_Ignore(result));
    CHECK(g_Replay->saved);
    CHECK(!Result_Ignore(Writer_Close(&failed)));
    REPLAY_FILE *const retry = M_Save(nullptr, true);
    CHECK_EQ_INT(retry->stages[1].input_count, 901);
    CHECK_EQ_INT(M_U32(retry->stages[1].record, 4), 901);
    CHECK_EQ_INT(retry->stages[1].fps_count, 30);
    CHECK_EQ_INT(retry->stages[1].inputs[900 * 6], 255);
    Replay_Free(retry);
    M_End();
#endif
}

TEST(retail_assets_record_save_and_restore_real_movement)
{
    READER probe;
    CHECK(Result_Ignore(Th11Data_OpenRetailArchive(&probe)));
    Reader_Close(&probe);
    GfxRecorder_Start();
    CHECK(Result_Ignore(Th11Data_MountRetail()));
    M_InitState();
    CHECK(Result_Ignore(Anm_Load(PLAYER_ANM_SLOT, "pl00.anm")));
    CHECK(Result_Ignore(Anm_Load(6, "bullet.anm")));
    CHECK(Result_Ignore(Player_LoadShotType("pl00a.sht", &m_Shot)));
    memset(&m_Primary, 0, sizeof(m_Primary));
    Anm_StartScript(&m_Primary, PLAYER_ANM_SLOT, 0);
    CHECK(
        Result_Ignore(Player_CreateMovement(&m_Movement, &m_Shot, &m_Primary)));
    Session_SetPower(g_Session->player.power_max);
    Player_SetMovementPosition(&m_Movement, (PLAYER_POINT) { -1234, 32100 });
    m_Movement.mode = 1;
    M_Record(false);
    M_Ticks(2);
    Replay_PrepareSave(1700000000, 0);
    REPLAY_FILE *const saved = M_Save(nullptr, false);
    M_CacheFile("retail.rpy", saved);
    M_Play("retail.rpy");
    CHECK_EQ_INT(m_Movement.fixed_pos.x, -1234);
    CHECK_EQ_INT(m_Movement.fixed_pos.y, 32100);
    CHECK_EQ_INT(m_Movement.option_count, m_Shot.power_levels);
    M_Ticks(2);
    CHECK_EQ_INT(g_Replay->frame, 2);
    Replay_Free(saved);
    M_End();
}

TEST(fps_sample_cursor_crosses_into_the_next_record_and_bounds_final_body)
{
    M_Begin();
    M_Rate(60);
    M_Record(false);
    M_Ticks(2);
    Session_SetStage(2);
    M_Record(false);
    M_Ticks(2);
    Replay_PrepareSave(1700000000, 0);
    Replay_Free(M_Save("sample-bound.rpy", false));
    Session_SetStage(1);
    M_Play("sample-bound.rpy");
    M_Ticks(1);
    CHECK_EQ_INT(g_Replay->fps, 60);
    M_Ticks(1);
    CHECK_EQ_INT(g_Replay->fps, 2);
    Session_SetStage(2);
    CHECK(Result_Ignore(
        Replay_Register(REPLAY_PLAY, "sample-bound.rpy", &m_Game, false)));
    CHECK(Result_Ignore(Replay_StartStage(&m_Movement, false)));
    Replay_SetPaused(false);
    M_Ticks(1);
    CHECK_EQ_INT(g_Replay->fps, 60);
    CHECK(Result_Ignore(Replay_SetGame(nullptr)));
    M_Ticks(2);
    CHECK_EQ_INT(g_Replay->frame, 1);
    CHECK_EQ_INT(g_Replay->fps, 60);
    CHECK(Result_Ignore(Replay_SetGame(&m_Game)));
    M_Ticks(1);
    CHECK_EQ_INT(g_Replay->frame, 2);
    CHECK_EQ_INT(g_Replay->fps, 0);
    M_End();
}

TEST(next_stage_constructor_and_start_snapshot_have_distinct_new_run_behavior)
{
    M_Begin();
    Session_AddScore(123);
    M_Record(true);
    M_Ticks(899);
    Session_SetStage(2);
    CHECK(
        Result_Ignore(Replay_Register(REPLAY_RECORD, nullptr, &m_Game, true)));
    CHECK(Result_Ignore(Replay_StartStage(&m_Movement, true)));
    Replay_SetPaused(false);
    M_Ticks(1);
    Replay_PrepareSave(1700000000, 0);
    REPLAY_FILE *const file = M_Save(nullptr, false);
    CHECK_EQ_INT(file->stages[1].input_count, 899);
    CHECK_EQ_INT(file->stages[2].input_count, 1);
    CHECK_EQ_INT(file->stages[1].score, 123);
    CHECK_EQ_INT(file->stages[2].score, 0);
    CHECK_EQ_INT(M_U32(file->stages[2].record, 0x8c), 1);
    CHECK_EQ_INT(M_U32(file->stages[2].record, 0x88), 0);
    Replay_Free(file);
    M_End();
}

TEST(slowdown_uses_sampled_totals_and_float_rounding)
{
    M_Begin();
    M_Rate(57);
    CHECK(g_FrameTiming->elapsed == 57 && g_FrameTiming->limit == 60);
    M_Record(false);
    M_Ticks(1);
    Replay_PrepareSave(1700000000, 0);
    REPLAY_FILE *const file = M_Save(nullptr, false);
    const float progress = (float)(57.0 / 60.0);
    const float expected = (float)(100.0 - progress * 100.0);
    CHECK(memcmp(&file->slowdown, &expected, sizeof(expected)) == 0);
    Replay_Free(file);
    M_End();
}

TEST(replay_fps_glyphs_take_a_color_per_rate_at_a_fixed_position)
{
    M_Begin();
    M_Record(false);
    M_Rate(29);
    M_Ticks(30);
    M_Rate(30);
    M_Ticks(30);
    M_Rate(50);
    M_Ticks(30);
    Replay_PrepareSave(1700000000, 0);
    Replay_Free(M_Save("glyphs.rpy", false));
    CHECK(Result_Ignore(Ascii_Register()));
    Ascii_Activate();
    Ascii_HideFrameRate(true);
    Ascii_SetShadow(false);
    M_Play("glyphs.rpy");
    for (int32_t i = 0; i < 3; i++) {
        M_Ticks(i == 2 ? 30 : 1);
        Gfx_BeginTick((GFX_COLOR) {});
        Chain_RunDraw();
        Gfx_EndTick();
        CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
        const GFX_VERTEX *const vertex = GfxRecorder_Quad(0)->vertices;
        CHECK(vertex->position.x == 391.5f);
        CHECK(vertex->position.y == 449.5f);
        const GFX_COLOR color = vertex->color;
        CHECK_EQ_INT(
            (uint32_t)color.alpha << 24 | (uint32_t)color.red << 16
                | (uint32_t)color.green << 8 | color.blue,
            m_DisplayColors[i]);
        CHECK_EQ_INT(g_AsciiText->color, 0xffffffffu);
    }
    M_End();
}

static int32_t m_BeforeFrame;
static int32_t m_AfterFrame;

static CHAIN_STATUS M_BeforeReplay(void *const arg)
{
    m_BeforeFrame = g_Replay->frame;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_AfterReplay(void *const arg)
{
    m_AfterFrame = g_Replay->frame;
    return CHAIN_CONTINUE;
}

TEST(calc_eleven_advances_between_neighbor_priorities)
{
    M_Begin();
    M_Record(false);
    CHAIN_ELEM before;
    CHAIN_ELEM after;
    Chain_InitElem(&before, M_BeforeReplay, nullptr);
    Chain_InitElem(&after, M_AfterReplay, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&before, 10)));
    CHECK(Result_Ignore(Chain_AddCalc(&after, 12)));
    M_Ticks(1);
    CHECK_EQ_INT(m_BeforeFrame, 0);
    CHECK_EQ_INT(m_AfterFrame, 1);
    M_End();
}

static void M_WriteReplayFixture(
    const char *const directory, const REPLAY_FILE *const file)
{
    char *const replay_dir = Str_Format("%s/replay", directory);
    CHECK(Result_Ignore(File_MakeDir(replay_dir)));
    Mem_Free(replay_dir);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(Result_Ignore(Replay_Write(&writer, file)));
    size_t size;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    Th11Data_WriteFile(directory, "replay/th11_01.rpy", bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
}

TEST(browser_cached_user_replay_wins_over_the_same_game_data_path)
{
    M_Begin();
    M_Record(false);
    M_Ticks(1);
    Replay_PrepareSave(1700000000, 0);
    REPLAY_FILE *const file = M_Save(nullptr, false);
    M_End();
    char *const game_directory = TestDir_Prepare("runtime-game-files");
    char *const user_directory = TestDir_Prepare("runtime-user-files");
    Th11Data_WriteArchive(game_directory, &m_Version, 1);
    const size_t stage_at = (size_t)(file->stages[1].record - file->body);
    M_Put32(file->body, stage_at + 0xc, 111);
    file->score = 111;
    M_WriteReplayFixture(game_directory, file);
    M_Put32(file->body, stage_at + 0xc, 222);
    file->score = 222;
    M_WriteReplayFixture(user_directory, file);
    GfxRecorder_Start();
    CHECK(Result_Ignore(NullHost_OpenFiles(game_directory, user_directory)));
    CHECK(Result_Ignore(Data_Mount()));
    M_InitState();
    READER reader;
    CHECK(Result_Ignore(Vfs_Open(
        Host_GetFiles(), "replay/th11_01.rpy", VFS_IN_MEMORY, &reader)));
    REPLAY_FILE *game_file = nullptr;
    CHECK(Result_Ignore(Replay_Load(&reader, &game_file)));
    Reader_Close(&reader);
    CHECK_EQ_INT(game_file->score, 111);
    Replay_Free(game_file);
    Saves_RequestReplayScan();
    Saves_ScanReplays();
    const SAVED_REPLAY *const slot = Saves_GetSlot(0);
    CHECK(slot != nullptr && slot->valid);
    CHECK_EQ_STR(slot->path, "replay/th11_01.rpy");
    CHECK_EQ_INT(slot->summary.score, 222);
    CHECK(Result_Ignore(
        Replay_Register(REPLAY_PLAY, slot->path, &m_Game, false)));
    CHECK_EQ_INT(g_Session->score.value, 222);
    Replay_Discard();
    Saves_Free();
    ReplayFiles_Clear();
    Chain_Shutdown();
    Render_Shutdown();
    Anm_Shutdown();
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Replay_Free(file);
    Mem_Free(game_directory);
    Mem_Free(user_directory);
}
