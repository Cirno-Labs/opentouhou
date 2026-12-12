#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/th08/fakes/fake.h"
#include "th08/buttons.h"
#include "th08/progress.h"
#include "th08/replay.h"
#include "th08/session.h"
#include "th08/settings.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "stg/chain.h"
#include "stg/random.h"
#include "stg/replay_files.h"

#include <string.h>

#define M_PATH "replay/th8_01.rpy"
#define M_MAX_CALCS 16
#define M_SEED 0x4321

static uint16_t m_Seen[M_MAX_CALCS];
static int32_t m_SeenCount;
static CHAIN_ELEM m_ObserverElem;

static const REPLAY_SAVE_INFO m_SaveInfo = {
    .name = "KUU",
    .date = "12/12",
    .slowdown = 1.5f,
};

// Keeps the play word that the player's priority sees in each calc.
static CHAIN_STATUS M_Observe(void *const arg)
{
    if (m_SeenCount < M_MAX_CALCS) {
        m_Seen[m_SeenCount] = g_Buttons->play_word;
    }
    m_SeenCount++;
    return CHAIN_CONTINUE;
}

static void M_SetUp(const int32_t stage, const bool in_replay)
{
    Replay_Discard();
    Chain_Shutdown();
    Chain_Init();
    memset(&fake_Gui, 0, sizeof(fake_Gui));
    memset(&fake_GuiState, 0, sizeof(fake_GuiState));
    memset(m_Seen, 0, sizeof(m_Seen));
    m_SeenCount = 0;
    Settings_Reset();
    Progress_Reset();
    Buttons_Clear();
    Buttons_ClearPlay();
    Replay_Reset();
    Session_Reset();
    Session_SetStage(stage);
    Session_SetPlaying(true);
    Session_SetReplay(in_replay);
    SESSION session = *g_Session;
    session.run.start_lives = (uint8_t)g_Settings->lives;
    Session_Restore(&session);
    Random_Seed(M_SEED);
    Chain_InitElem(&m_ObserverElem, M_Observe, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&m_ObserverElem, 9)));
}

static void M_TearDown(void)
{
    Replay_Discard();
    Chain_Shutdown();
    ReplayFiles_Clear();
}

// Runs a calc with word held.
static void M_Calc(const uint16_t word)
{
    const BUTTONS_SAMPLE held = Buttons_DecodeWord(word);
    Buttons_Latch(&held);
    const BUTTONS_SAMPLE no_pad = {};
    FakeHost_SetDeviceInput(INPUT_DEVICE_GAMEPAD, &no_pad, sizeof(no_pad));
    FakeHost_SetDeviceInput(INPUT_DEVICE_JOYSTICK, &no_pad, sizeof(no_pad));
    Buttons_Update();
    Chain_RunCalc();
}

static void M_Calcs(const uint16_t word, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        M_Calc(word);
    }
}

// Saves the recording and keeps it at M_PATH. Returns its size.
static size_t M_Save(void)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, M_PATH);
    CHECK(Result_Log(Replay_Save(&writer, &m_SaveInfo), LOG_LEVEL_ERROR));
    size_t size = 0;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    if (size != 0) {
        ReplayFiles_Add(M_PATH, data, size);
    } else if (data != nullptr) {
        Allocator_Free(&g_HeapAllocator, data, size);
    }
    return size;
}

static REPLAY_FILE *M_LoadSaved(void)
{
    size_t size = 0;
    const uint8_t *const data = ReplayFiles_Find(M_PATH, &size);
    CHECK(data != nullptr);
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    REPLAY_FILE *file = nullptr;
    CHECK(Result_Log(Replay_Load(&reader, &file), LOG_LEVEL_ERROR));
    Reader_Close(&reader);
    return file;
}

static REPLAY_STAGE *M_Stage(const uint16_t seed, const int32_t frame_count)
{
    REPLAY_STAGE *const stage = Mem_AllocZ(sizeof(REPLAY_STAGE));
    stage->rng_seed = seed;
    stage->frames = Mem_AllocArrZ((size_t)frame_count, sizeof(REPLAY_FRAME));
    stage->frame_count = frame_count;
    for (int32_t i = 0; i < frame_count; i++) {
        stage->frames[i].buttons = (uint16_t)(0x40 + i);
    }
    return stage;
}

// Gives each stage of file a frame rate of 60, writes file to M_PATH and
// releases it.
static void M_Keep(REPLAY_FILE *const file)
{
    for (int32_t slot = 0; slot < STAGE_COUNT; slot++) {
        if (file->stages[slot] != nullptr) {
            file->fps[slot] = Mem_AllocZ(2);
            file->fps[slot][0] = 60;
            file->fps[slot][1] = 60;
            file->fps_counts[slot] = 2;
        }
    }
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, M_PATH);
    CHECK(Result_Log(Replay_Write(&writer, file), LOG_LEVEL_ERROR));
    size_t size = 0;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    ReplayFiles_Add(M_PATH, data, size);
    Replay_Free(file);
}

static REPLAY_FILE *M_File(void)
{
    REPLAY_FILE *const file = Mem_AllocZ(sizeof(REPLAY_FILE));
    file->shot = SHOT_TYPE_MAGIC_TEAM;
    file->difficulty = 2;
    file->spell_card = -1;
    file->random[0] = 0x40;
    file->config[0x1c] = 4;
    return file;
}

TEST(a_recording_plays_back_to_the_buttons_it_recorded)
{
    ReplayFiles_Clear();
    const uint16_t words[] = { 0x1, 0x3, 0x0, 0x10, 0x11, 0x2 };
    M_SetUp(STAGE_1, false);
    CHECK(Result_Ignore(Replay_Register(REPLAY_RECORD, "replay/th8_00.rpy")));
    for (size_t i = 0; i < sizeof(words) / sizeof(words[0]); i++) {
        M_Calc(words[i]);
    }
    uint16_t recorded[M_MAX_CALCS];
    const int32_t count = m_SeenCount;
    memcpy(recorded, m_Seen, sizeof(recorded));
    CHECK_EQ_INT(recorded[0], 0);
    CHECK_EQ_INT(recorded[2], 0x3);
    Replay_EndStage();
    CHECK(M_Save() != 0);
    M_SetUp(STAGE_1, true);
    CHECK(Result_Log(Replay_Register(REPLAY_PLAY, M_PATH), LOG_LEVEL_ERROR));
    M_Calcs(0xff, count);
    CHECK(memcmp(recorded, m_Seen, sizeof(recorded)) == 0);
    M_TearDown();
}

TEST(save_writes_the_stage_with_two_empty_frames_and_three_new_keys)
{
    M_SetUp(STAGE_3, false);
    SESSION session = *g_Session;
    session.gauge.value = -300;
    session.night.clock = 2;
    session.player.lives = 3.0f;
    session.player.max_point_value = 51230;
    session.run.rng_seed = 0x1234;
    Session_Restore(&session);
    CHECK(Result_Ignore(Replay_Register(REPLAY_RECORD, "replay/th8_00.rpy")));
    M_Calcs(0x3, 3);
    session = *g_Session;
    session.score.value = 4444;
    session.score.shown = 4440;
    Session_Restore(&session);
    Replay_EndStage();
    RANDOM_STATE rng = *g_Random;
    RandomState_U16InRange(&rng, 0x80);
    RandomState_U16InRange(&rng, 0x100);
    RandomState_U16InRange(&rng, 0x100);
    CHECK(M_Save() != 0);
    CHECK_EQ_INT(g_Random->seed, rng.seed);
    REPLAY_FILE *const file = M_LoadSaved();
    CHECK_EQ_STR(file->name, "KUU");
    CHECK_EQ_STR(file->date, "12/12");
    CHECK(file->slowdown == 1.5f);
    CHECK(file->slowdown_plus == 1.5f + 1.12f);
    CHECK_EQ_INT(file->saved, 1);
    CHECK_EQ_INT(file->format_version, 30);
    CHECK_EQ_INT(file->score, 4440);
    CHECK_EQ_INT(file->exe_size, EXE_SIZE);
    CHECK_EQ_INT(file->exe_checksum, EXE_CHECKSUM);
    CHECK_EQ_INT(file->spell_card, -1);
    CHECK_EQ_INT(file->config[0x1c], g_Settings->lives);
    const REPLAY_STAGE *const stage = file->stages[STAGE_3];
    CHECK_EQ_INT(stage->score, 4444);
    CHECK_EQ_INT(stage->gauge, -300);
    CHECK_EQ_INT(stage->clock, 2);
    CHECK_EQ_INT(stage->lives, 3);
    CHECK_EQ_INT(stage->max_point_value, 51230);
    CHECK_EQ_INT(stage->rng_seed, 0x1234);
    // The leading empty frame, three recorded, two empty, two words.
    CHECK_EQ_INT(stage->frame_count, 8);
    CHECK_EQ_INT(stage->frames[3].buttons, 0x3);
    CHECK_EQ_INT(stage->frames[4].buttons, 0);
    CHECK_EQ_INT(stage->frames[5].buttons, 0);
    Replay_Free(file);
    M_TearDown();
}

TEST(a_stage_that_the_session_left_ends_on_its_last_recorded_frame)
{
    M_SetUp(STAGE_1, false);
    CHECK(Result_Ignore(Replay_Register(REPLAY_RECORD, "replay/th8_00.rpy")));
    M_Calcs(0x1, 4);
    SESSION session = *g_Session;
    session.score.value = 777;
    session.run.stage = STAGE_2;
    Session_Restore(&session);
    Replay_EndStage();
    CHECK(Result_Ignore(Replay_Register(REPLAY_RECORD, "replay/th8_00.rpy")));
    M_Calcs(0x2, 2);
    CHECK(M_Save() != 0);
    REPLAY_FILE *const file = M_LoadSaved();
    CHECK_EQ_INT(file->stages[STAGE_1]->frame_count, 5);
    CHECK_EQ_INT(file->stages[STAGE_1]->frames[4].buttons, 0x1);
    CHECK_EQ_INT(file->stages[STAGE_1]->score, 777);
    CHECK_EQ_INT(file->stages[STAGE_2]->frame_count, 6);
    Replay_Free(file);
    M_TearDown();
}

TEST(recording_keeps_three_frames_once_the_stage_clear_starts)
{
    M_SetUp(STAGE_1, false);
    CHECK(Result_Ignore(Replay_Register(REPLAY_RECORD, "replay/th8_00.rpy")));
    M_Calcs(0x1, 2);
    fake_GuiState.stage_clear.shown = 1;
    M_Calcs(0x2, 5);
    // The buttons still reach gameplay.
    CHECK_EQ_INT(m_Seen[6], 0x2);
    CHECK(M_Save() != 0);
    REPLAY_FILE *const file = M_LoadSaved();
    CHECK_EQ_INT(file->stages[STAGE_1]->frame_count, 1 + 5 + 3);
    Replay_Free(file);
    M_TearDown();
}

TEST(slow_mode_records_nothing_and_saves_nothing)
{
    M_SetUp(STAGE_1, false);
    Session_SetScoreDisabled(true);
    CHECK(Result_Ignore(Replay_Register(REPLAY_RECORD, "replay/th8_00.rpy")));
    M_Calcs(0x1, 3);
    CHECK_EQ_INT(m_Seen[2], 0x1);
    CHECK_EQ_INT(M_Save(), 0);
    M_TearDown();
}

TEST(playback_restores_the_stage_state_with_the_score_of_the_stage_before)
{
    REPLAY_FILE *const file = M_File();
    file->stages[STAGE_2] = M_Stage(0x1111, 4);
    file->stages[STAGE_2]->score = 9000;
    REPLAY_STAGE *const stage = M_Stage(0x2222, 4);
    stage->lives = 5;
    stage->bombs = 2;
    stage->power = 96;
    stage->gauge = 1500;
    stage->clock = 3;
    stage->rank = 12;
    stage->point_extends = 2;
    stage->next_extend_points = 300;
    stage->max_point_value = 60000;
    file->stages[STAGE_4B] = stage;
    M_Keep(file);
    M_SetUp(STAGE_4B, true);
    CHECK(Result_Log(Replay_Register(REPLAY_PLAY, M_PATH), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_Random->seed, 0x2222);
    CHECK_EQ_INT(g_Session->run.character, SHOT_TYPE_MAGIC_TEAM);
    CHECK_EQ_INT(g_Session->run.difficulty, 2);
    CHECK_EQ_INT(g_Session->run.start_lives, 4);
    CHECK(g_Session->player.lives == 5.0f);
    CHECK(g_Session->player.bombs == 2.0f);
    CHECK(g_Session->player.power == 96.0f);
    CHECK_EQ_INT(g_Session->gauge.value, 1500);
    CHECK_EQ_INT(g_Session->night.clock, 3);
    CHECK_EQ_INT(g_Session->rank.value, 12);
    CHECK_EQ_INT(g_Session->player.extends, 2);
    CHECK_EQ_INT(g_Session->player.next_extend_items, 300);
    CHECK_EQ_INT(g_Session->player.max_point_value, 60000);
    CHECK_EQ_INT(g_Session->score.value, 9000);
    CHECK_EQ_INT(g_Session->score.shown, 9000);
    CHECK(Replay_HasStage(STAGE_2));
    CHECK(!Replay_HasStage(STAGE_3));
    CHECK(Replay_HasStage(STAGE_4B));
    M_TearDown();
}

TEST(each_stage_of_a_playback_starts_from_its_own_seed)
{
    REPLAY_FILE *const file = M_File();
    file->stages[STAGE_1] = M_Stage(0x1111, 4);
    file->stages[STAGE_2] = M_Stage(0x2222, 4);
    M_Keep(file);
    M_SetUp(STAGE_1, true);
    CHECK(Result_Log(Replay_Register(REPLAY_PLAY, M_PATH), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_Random->seed, 0x1111);
    M_Calcs(0, 2);
    CHECK_EQ_INT(m_Seen[1], 0x41);
    Session_SetStage(STAGE_2);
    CHECK(Result_Log(Replay_Register(REPLAY_PLAY, M_PATH), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_Random->seed, 0x2222);
    // Each stage plays from its own leading frame.
    M_Calcs(0, 1);
    CHECK_EQ_INT(m_Seen[2], 0x40);
    Session_SetStage(STAGE_3);
    CHECK(!Result_Ignore(Replay_Register(REPLAY_PLAY, M_PATH)));
    // A stage that failed to load plays nothing.
    M_Calcs(0, 1);
    CHECK_EQ_INT(m_Seen[3], 0);
    M_TearDown();
}

TEST(playback_keeps_the_clear_level_it_was_recorded_with)
{
    REPLAY_FILE *const file = M_File();
    file->clear_level = 2;
    file->stages[STAGE_5] = M_Stage(0x5555, 4);
    M_Keep(file);
    M_SetUp(STAGE_5, true);
    CHECK(Result_Log(Replay_Register(REPLAY_PLAY, M_PATH), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_Session->run.replay_clear_level, 2);
    M_TearDown();
}

TEST(playback_stops_once_the_stage_clear_starts)
{
    REPLAY_FILE *const file = M_File();
    file->stages[STAGE_1] = M_Stage(0x1111, 8);
    M_Keep(file);
    M_SetUp(STAGE_1, true);
    CHECK(Result_Log(Replay_Register(REPLAY_PLAY, M_PATH), LOG_LEVEL_ERROR));
    M_Calcs(0, 2);
    fake_GuiState.stage_clear.shown = 1;
    M_Calcs(0, 2);
    CHECK_EQ_INT(m_Seen[3], 0x41);
    M_TearDown();
}

TEST(fast_playback_runs_five_calcs_a_tick_without_a_boss)
{
    REPLAY_FILE *const file = M_File();
    file->stages[STAGE_1] = M_Stage(0x1111, 12);
    M_Keep(file);
    M_SetUp(STAGE_1, true);
    Replay_SetSpeed(REPLAY_SPEED_FAST);
    CHECK(Result_Log(Replay_Register(REPLAY_PLAY, M_PATH), LOG_LEVEL_ERROR));
    // The first tick ends on the fourth calc, as the count starts at 0.
    M_Calc(0);
    CHECK_EQ_INT(m_SeenCount, 4);
    M_Calc(0);
    CHECK_EQ_INT(m_SeenCount, 9);
    CHECK_EQ_INT(m_Seen[8], 0x48);
    Session_SetBoss(true);
    M_Calc(0);
    CHECK_EQ_INT(m_SeenCount, 10);
    M_TearDown();
}

TEST(skippable_dialogue_plays_three_calcs_a_tick)
{
    REPLAY_FILE *const file = M_File();
    file->stages[STAGE_1] = M_Stage(0x1111, 12);
    M_Keep(file);
    M_SetUp(STAGE_1, true);
    CHECK(Result_Log(Replay_Register(REPLAY_PLAY, M_PATH), LOG_LEVEL_ERROR));
    fake_Gui.msg_running = true;
    fake_Gui.msg_skippable = true;
    M_Calc(0);
    CHECK_EQ_INT(m_SeenCount, 2);
    M_Calc(0);
    CHECK_EQ_INT(m_SeenCount, 5);
    CHECK_EQ_INT(m_Seen[4], 0x44);
    M_TearDown();
}
