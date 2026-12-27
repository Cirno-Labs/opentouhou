#include "tests/test.h"
#include "th095/buttons.h"
#include "th095/replay.h"
#include "th095/saves.h"
#include "th095/session.h"
#include "th095/settings.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "stg/chain.h"
#include "stg/random.h"
#include "stg/replay_files.h"

#include <string.h>

#define M_PATH "replay/th95_01.rpy"
#define M_FRAMES 70

// Holds a buffer that a writer filled.
typedef struct {
    uint8_t *data;
    size_t size;
    size_t capacity;
} M_BUFFER;

static void M_Release(M_BUFFER *const buffer)
{
    Allocator_Free(&g_HeapAllocator, buffer->data, buffer->capacity);
}

static M_BUFFER M_Take(WRITER *const writer)
{
    M_BUFFER buffer = { .size = Writer_Tell(writer) };
    buffer.data = Writer_TakeBuffer(writer, &buffer.capacity);
    CHECK(Result_Ignore(Writer_Close(writer)));
    return buffer;
}

static RESULT M_Load(const M_BUFFER *const buffer, REPLAY_FILE **const out)
{
    READER reader;
    Reader_OpenBuffer(&reader, buffer->data, buffer->size, nullptr);
    const RESULT result = Replay_Load(&reader, out);
    Reader_Close(&reader);
    return result;
}

// Returns a button word that changes from calc to calc.
static uint16_t M_WordAt(const int32_t i)
{
    static const uint16_t words[] = {
        0,
        BUTTONS_MASK_left,
        BUTTONS_MASK_left | BUTTONS_MASK_photo,
        BUTTONS_MASK_aim | BUTTONS_MASK_up,
        BUTTONS_MASK_right,
    };
    return words[(i / 3) % 5];
}

static void M_RunCalc(const uint16_t word)
{
    const BUTTONS_SAMPLE sample = Buttons_DecodeWord(word);
    Buttons_Latch(&sample);
    Buttons_Update();
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
}

static void M_Start(void)
{
    Chain_Shutdown();
    Chain_Init();
    Settings_Reset();
    Session_Reset();
    Replay_Select(nullptr);
}

// Records M_FRAMES calcs of level 3 scene 2 on seed 0x1234 and saves them.
static M_BUFFER M_Record(void)
{
    M_Start();
    Session_SetScene(2, 1);
    Random_Seed(0x1234);
    CHECK(Result_Log(Replay_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Replay_StartInputs(), LOG_LEVEL_ERROR));
    for (int32_t i = 0; i < M_FRAMES; i++) {
        M_RunCalc(M_WordAt(i));
        CHECK(g_PlayButtons->word == M_WordAt(i));
    }
    Session_AddScore(4560);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    const REPLAY_SAVE_INFO info = { .name = "AYA", .date = 1000000 };
    CHECK(Result_Log(Replay_Save(&writer, &info), LOG_LEVEL_ERROR));
    Replay_Discard();
    return M_Take(&writer);
}

TEST(save_writes_the_scene_and_its_inputs)
{
    M_BUFFER buffer = M_Record();
    CHECK_EQ_INT(memcmp(buffer.data, "t95r", 4), 0);
    REPLAY_FILE *file = nullptr;
    CHECK(Result_Log(M_Load(&buffer, &file), LOG_LEVEL_ERROR));
    CHECK_EQ_STR(file->name, "AYA     ");
    CHECK_EQ_INT(file->level, 2);
    CHECK_EQ_INT(file->scene, 1);
    CHECK_EQ_INT(file->rng_seed, 0x1234);
    CHECK_EQ_INT(file->date, 1000000u);
    CHECK_EQ_INT(file->score, g_Session->score);
    CHECK_EQ_INT(file->input_count, M_FRAMES);
    CHECK_EQ_INT(file->fps_count, (M_FRAMES + 29) / 30);
    CHECK_EQ_INT(file->fps[0], 60);
    uint16_t input[3];
    memcpy(input, file->inputs + 3 * REPLAY_INPUT_SIZE, sizeof(input));
    CHECK_EQ_INT(input[0], M_WordAt(3));
    CHECK_EQ_INT(input[1], BUTTONS_MASK_left);
    CHECK_EQ_INT(input[2], 0);
    CHECK_EQ_INT(file->body[0], 2 * SCORE_SCENE_STRIDE + 1);
    // The record keeps the default bindings: photo on a joystick's button
    // 0, and aim on Z for both players.
    CHECK_EQ_INT(file->body[0x18 + 2], 0);
    CHECK_EQ_INT(file->body[0x18 + 0x12], 90);
    CHECK_EQ_INT(file->body[0x18 + 0x36 + 0x12], 90);
    Replay_Free(file);
    M_Release(&buffer);
}

TEST(save_writes_the_info_and_the_comment)
{
    M_BUFFER buffer = M_Record();
    uint32_t packed_size = 0;
    memcpy(&packed_size, buffer.data + 0x1c, sizeof(packed_size));
    uint32_t user_offset = 0;
    memcpy(&user_offset, buffer.data + 0xc, sizeof(user_offset));
    CHECK_EQ_INT(user_offset, packed_size + 0x24);
    const char *const user = (const char *)buffer.data + user_offset;
    CHECK_EQ_INT(memcmp(user, "USER", 4), 0);
    uint32_t chunk = 0;
    memcpy(&chunk, user + 4, sizeof(chunk));
    CHECK_EQ_INT(chunk % 4, 0u);
    CHECK(strstr(user + 0xc, "Version 1.02a\r\nName AYA     \r\n") != nullptr);
    CHECK(strstr(user + 0xc, "Level 3\r\nScene 2\r\n") != nullptr);
    CHECK(strstr(user + 0xc, "Slow Rate 0.00\r\n") != nullptr);
    const char *const comment = user + chunk;
    CHECK_EQ_INT(memcmp(comment, "USER", 4), 0);
    CHECK_EQ_INT(comment[8], 1);
    CHECK_EQ_INT(user_offset + chunk + 0x20, buffer.size);
    M_Release(&buffer);
}

TEST(playback_plays_back_a_saved_recording)
{
    M_BUFFER buffer = M_Record();
    M_Start();
    ReplayFiles_Add(M_PATH, buffer.data, buffer.size);
    Random_Seed(0);
    Replay_Select(M_PATH);
    CHECK(Result_Log(Replay_Register(), LOG_LEVEL_ERROR));
    CHECK(Replay_IsPlaying());
    CHECK_EQ_INT(g_Random->seed, 0x1234);
    CHECK_EQ_INT(g_Session->level, 2);
    CHECK_EQ_INT(g_Session->scene, 1);
    CHECK(Result_Log(Replay_StartInputs(), LOG_LEVEL_ERROR));
    for (int32_t i = 0; i < M_FRAMES; i++) {
        M_RunCalc(BUTTONS_MASK_down);
        CHECK_EQ_INT(g_PlayButtons->word, M_WordAt(i));
    }
    M_RunCalc(BUTTONS_MASK_down);
    CHECK_EQ_INT(g_PlayButtons->word, 0);
    Replay_Discard();
    CHECK(!Replay_IsPlaying());
    Replay_Select(nullptr);
    ReplayFiles_Clear();
}

TEST(playback_fails_without_the_replay)
{
    M_Start();
    Replay_Select("replay/th95_02.rpy");
    CHECK(!Result_Ignore(Replay_Register()));
    CHECK(!Replay_IsPlaying());
    Replay_Select(nullptr);
}

TEST(save_writes_nothing_while_playing_or_without_a_recording)
{
    M_Start();
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    const REPLAY_SAVE_INFO info = { .name = "AYA" };
    CHECK(Result_Log(Replay_Save(&writer, &info), LOG_LEVEL_ERROR));
    M_BUFFER buffer = M_Take(&writer);
    CHECK_EQ_INT(buffer.size, 0u);
    M_Release(&buffer);
}

TEST(load_rejects_another_magic)
{
    M_BUFFER buffer = M_Record();
    buffer.data[3] = 'x';
    REPLAY_FILE *file = nullptr;
    CHECK(!Result_Ignore(M_Load(&buffer, &file)));
    CHECK(file == nullptr);
    M_Release(&buffer);
}

TEST(load_rejects_inputs_past_the_data)
{
    M_Start();
    Session_SetScene(0, 0);
    REPLAY_FILE file = { .body_size = REPLAY_RECORD_SIZE };
    uint8_t body[REPLAY_RECORD_SIZE] = {};
    const uint32_t inputs_size = 6;
    memcpy(body + 0xf0, &inputs_size, sizeof(inputs_size));
    file.body = body;
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(Result_Log(Replay_Write(&writer, &file), LOG_LEVEL_ERROR));
    M_BUFFER buffer = M_Take(&writer);
    REPLAY_FILE *out = nullptr;
    CHECK(!Result_Ignore(M_Load(&buffer, &out)));
    M_Release(&buffer);
}
