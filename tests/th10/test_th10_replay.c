#include "tests/test.h"
#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/buttons.h"
#include "th10/frame_timer.h"
#include "th10/player.h"
#include "th10/replay.h"
#include "th10/session.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/io/file.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "stg/chain.h"
#include "stg/crypt.h"
#include "stg/lzss.h"
#include "stg/random.h"
#include "stg/replay_files.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define M_SUMMARY_SIZE 0x64
#define M_BODY_CAPACITY 0x1000

typedef struct {
    uint8_t body[M_BODY_CAPACITY];
    size_t size;
} M_BODY;

static M_BODY m_Body;

static void M_PutI32(uint8_t *const at, const int32_t value)
{
    memcpy(at, &value, sizeof(value));
}

// Starts a body with a summary of name and stage_count stages.
static void M_StartBody(const char *const name, const int32_t stage_count)
{
    memset(&m_Body, 0, sizeof(m_Body));
    uint8_t *const summary = m_Body.body;
    memcpy(summary, name, strlen(name));
    M_PutI32(summary + 0xc, 1187389820);
    M_PutI32(summary + 0x10, 19946026);
    const float slowdown = 1.5f;
    memcpy(summary + 0x48, &slowdown, sizeof(slowdown));
    M_PutI32(summary + 0x4c, stage_count);
    M_PutI32(summary + 0x50, 1);
    M_PutI32(summary + 0x54, 2);
    M_PutI32(summary + 0x58, 3);
    M_PutI32(summary + 0x5c, 8);
    M_PutI32(summary + 0x60, 4);
    m_Body.size = M_SUMMARY_SIZE;
}

// Appends the record of stage with input_count inputs and extra bytes
// after them.
static void M_AddStage(
    const int16_t stage, const int32_t score, const int32_t input_count,
    const int32_t extra)
{
    uint8_t *const record = m_Body.body + m_Body.size;
    memcpy(record, &stage, sizeof(stage));
    const uint16_t seed = (uint16_t)(0x1234 + stage);
    memcpy(record + 2, &seed, sizeof(seed));
    const int32_t data_size = input_count * REPLAY_INPUT_SIZE + extra;
    M_PutI32(record + 4, input_count);
    M_PutI32(record + 8, data_size);
    M_PutI32(record + 0xc, score);
    M_PutI32(record + 0x1b4, stage);
    uint8_t *const data = record + REPLAY_STAGE_RECORD_SIZE;
    for (int32_t i = 0; i < data_size; i++) {
        data[i] = (uint8_t)(stage * 16 + i);
    }
    m_Body.size += REPLAY_STAGE_RECORD_SIZE + (size_t)data_size;
}

// Packs and encrypts the body as the original saves it, behind a header
// of magic and version.
static uint8_t *M_Build(
    const uint32_t magic, const uint16_t version, size_t *const size)
{
    WRITER packer;
    Writer_OpenBuffer(&packer, &g_HeapAllocator, nullptr);
    Lzss_Encode(m_Body.body, m_Body.size, &packer);
    size_t packed_size = 0;
    uint8_t *const packed = Writer_TakeBuffer(&packer, &packed_size);
    CHECK(Result_Ignore(Writer_Close(&packer)));
    uint8_t *const once = Mem_Alloc(packed_size);
    uint8_t *const twice = Mem_Alloc(packed_size);
    const CRYPT_KEY inner = { 0x3d, 0x7a, 0x80, (int32_t)packed_size };
    const CRYPT_KEY outer = { 0xaa, 0xe1, 0x400, (int32_t)packed_size };
    Crypt_Encrypt(packed, packed_size, &inner, once);
    Crypt_Encrypt(once, packed_size, &outer, twice);
    Allocator_Free(&g_HeapAllocator, packed, packed_size);

    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Writer_WriteU32(&writer, magic);
    Writer_WriteU16(&writer, version);
    const uint8_t header[0x16] = { [6] = 0x0c, [7] = 0x07, [8] = 1 };
    Writer_WriteBytes(&writer, header, sizeof(header));
    Writer_WriteU32(&writer, (uint32_t)packed_size);
    Writer_WriteU32(&writer, (uint32_t)m_Body.size);
    Writer_WriteBytes(&writer, twice, packed_size);
    Writer_WriteBytes(&writer, "USER", 4);
    uint8_t *const data = Writer_TakeBuffer(&writer, size);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    Mem_Free(once);
    Mem_Free(twice);
    return data;
}

static RESULT M_Load(
    const uint32_t magic, const uint16_t version, REPLAY_FILE **const out)
{
    size_t size = 0;
    uint8_t *const data = M_Build(magic, version, &size);
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    const RESULT result = Replay_Load(&reader, out);
    Reader_Close(&reader);
    Allocator_Free(&g_HeapAllocator, data, size);
    return result;
}

TEST(a_replay_holds_its_summary_and_stages)
{
    M_StartBody("Halbarad", 3);
    M_AddStage(1, 0, 3, 5);
    M_AddStage(2, 1324025, 2, 0);
    M_AddStage(3, 4193910, 0, 7);
    REPLAY_FILE *file = nullptr;
    CHECK(Result_Ignore(M_Load(0x72303174, 5, &file)));
    CHECK_EQ_STR(file->name, "Halbarad");
    CHECK_EQ_INT(file->date, 1187389820);
    CHECK_EQ_INT(file->score, 19946026);
    CHECK(file->slowdown == 1.5f);
    CHECK_EQ_INT(file->character, 1);
    CHECK_EQ_INT(file->shot_type, 2);
    CHECK_EQ_INT(file->difficulty, 3);
    CHECK_EQ_INT(file->last_stage, 8);
    CHECK_EQ_INT(file->continues, 4);
    CHECK_EQ_INT(file->header[6], 0x0c);
    CHECK(file->stages[0].record == nullptr);
    CHECK(file->stages[4].record == nullptr);
    CHECK_EQ_INT(file->stages[2].rng_seed, 0x1236);
    CHECK_EQ_INT(file->stages[2].score, 1324025);
    CHECK_EQ_INT(file->stages[2].continues, 2);
    CHECK_EQ_INT(file->stages[1].input_count, 3);
    CHECK_EQ_INT(file->stages[1].inputs[0], 16);
    CHECK_EQ_INT(file->stages[3].inputs[0], 48);
    Replay_Free(file);
}

TEST(the_summary_takes_a_stage_end_from_the_next_stage)
{
    M_StartBody("Smashy  ", 3);
    M_AddStage(5, 300, 1, 0);
    M_AddStage(6, 400, 1, 0);
    M_AddStage(7, 500, 1, 0);
    REPLAY_FILE *file = nullptr;
    CHECK(Result_Ignore(M_Load(0x72303174, 5, &file)));
    REPLAY_SUMMARY summary;
    Replay_Summarize(file, &summary);
    Replay_Free(file);
    CHECK_EQ_STR(summary.name, "Smashy  ");
    CHECK(!summary.stages[4]);
    CHECK(summary.stages[5] && summary.stages[6] && summary.stages[7]);
    CHECK_EQ_INT(summary.stage_scores[5], 400);
    CHECK_EQ_INT(summary.stage_continues[5], 6);
    CHECK_EQ_INT(summary.stage_scores[6], 19946026);
    CHECK_EQ_INT(summary.stage_continues[6], 4);
    CHECK_EQ_INT(summary.stage_scores[7], 19946026);
}

TEST(a_count_of_eight_stages_indexes_six)
{
    M_StartBody("A", 8);
    for (int16_t stage = 1; stage <= 7; stage++) {
        M_AddStage(stage, stage * 100, 1, 0);
    }
    REPLAY_FILE *file = nullptr;
    CHECK(Result_Ignore(M_Load(0x72303174, 5, &file)));
    CHECK(file->stages[6].record != nullptr);
    CHECK(file->stages[7].record == nullptr);
    Replay_Free(file);
}

TEST(another_magic_or_version_fails)
{
    M_StartBody("A", 1);
    M_AddStage(1, 0, 1, 0);
    REPLAY_FILE *file = nullptr;
    CHECK(!Result_Ignore(M_Load(0x72303074, 5, &file)));
    CHECK(file == nullptr);
    CHECK(!Result_Ignore(M_Load(0x72303174, 4, &file)));
    CHECK(file == nullptr);
}

TEST(a_stage_past_the_data_fails)
{
    M_StartBody("A", 2);
    M_AddStage(1, 0, 1, 0);
    REPLAY_FILE *file = nullptr;
    CHECK(!Result_Ignore(M_Load(0x72303174, 5, &file)));
    CHECK(file == nullptr);
}

TEST(a_stage_number_out_of_range_fails)
{
    M_StartBody("A", 1);
    M_AddStage(8, 0, 1, 0);
    REPLAY_FILE *file = nullptr;
    CHECK(!Result_Ignore(M_Load(0x72303174, 5, &file)));
}

// Loads every .rpy file of the folder that $TH10_REPLAYS names, replays
// that the original saved, and skips without it.
// Holds the CP932 bytes of the title of the run's info and of the comment
// notice, as the original's executable holds them.
#define M_INFO_TITLE                                                           \
    "\x93\x8c\x95\xfb\x95\x97\x90_\x98^ \x83\x8a\x83v\x83\x8c\x83"             \
    "C\x83t\x83@\x83"                                                          \
    "C\x83\x8b\x8f\xee\x95\xf1\r\n"
#define M_COMMENT                                                              \
    "\x83R\x83\x81\x83\x93\x83g\x82\xf0\x8f\x91\x82\xaf\x82\xdc\x82\xb7"

static uint32_t M_U32At(const uint8_t *const data, const size_t at)
{
    uint32_t value = 0;
    memcpy(&value, data + at, sizeof(value));
    return value;
}

// Writes file with Replay_Write into a new buffer.
static uint8_t *M_Write(const REPLAY_FILE *const file, size_t *const size)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(Result_Log(Replay_Write(&writer, file), LOG_LEVEL_ERROR));
    *size = Writer_Tell(&writer);
    size_t capacity = 0;
    uint8_t *const data = Writer_TakeBuffer(&writer, &capacity);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    return data;
}

// Checks the "USER" section at *at: its kind and its text, then moves *at
// past it.
static void M_CheckUser(
    const uint8_t *const data, size_t *const at, const uint8_t kind,
    const char *const text)
{
    const size_t length = strlen(text);
    const size_t padded = (0xc + length + 1 + 3) & ~(size_t)3;
    CHECK(memcmp(data + *at, "USER", 4) == 0);
    CHECK_EQ_INT(M_U32At(data, *at + 4), padded);
    CHECK_EQ_INT(data[*at + 8], kind);
    CHECK(memcmp(data + *at + 0xc, text, length) == 0);
    for (size_t i = 0xc + length; i < padded; i++) {
        CHECK_EQ_INT(data[*at + i], 0);
    }
    *at += padded;
}

// Returns the date line of the run's info for date.
static void M_DateLine(char *const out, const size_t size, const time_t date)
{
    const struct tm *const local = localtime(&date);
    snprintf(
        out, size, "Date %.2d/%.2d/%.2d %.2d:%.2d\r\n", local->tm_year % 100,
        local->tm_mon + 1, local->tm_mday, local->tm_hour, local->tm_min);
}

TEST(a_written_replay_reads_back_byte_for_byte)
{
    M_StartBody("ABC     ", 2);
    M_AddStage(1, 100, 10, 2);
    M_AddStage(2, 200, 5, 1);
    size_t built_size = 0;
    uint8_t *const built = M_Build(0x72303174, 5, &built_size);
    REPLAY_FILE *file = nullptr;
    CHECK(Result_Log(M_Load(0x72303174, 5, &file), LOG_LEVEL_ERROR));
    size_t size = 0;
    uint8_t *const data = M_Write(file, &size);

    const uint32_t packed_size = M_U32At(data, 0x1c);
    CHECK_EQ_INT(M_U32At(data, 0), 0x72303174);
    CHECK_EQ_INT(data[4] | data[5] << 8, 5);
    CHECK_EQ_INT(M_U32At(data, 0xc), packed_size + 0x24);
    CHECK(memcmp(data + 0x10, built + 0x10, 0xc) == 0);
    CHECK_EQ_INT(M_U32At(data, 0x20), m_Body.size);
    CHECK_EQ_INT(packed_size, M_U32At(built, 0x1c));
    CHECK(memcmp(data + 0x24, built + 0x24, packed_size) == 0);

    char date[64];
    M_DateLine(date, sizeof(date), 1187389820);
    char info[512];
    snprintf(
        info, sizeof(info),
        M_INFO_TITLE
        "Version 1.00a\r\nName ABC     \r\n%sChara MarisaC\r\n"
        "Rank Lunatic\r\nStage All Clear\r\nScore 19946026\r\n"
        "Slow Rate 1.50\r\n",
        date);
    size_t at = 0x24 + packed_size;
    M_CheckUser(data, &at, 0, info);
    M_CheckUser(data, &at, 1, M_COMMENT);
    CHECK_EQ_INT(at, size);

    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    REPLAY_FILE *again = nullptr;
    CHECK(Result_Log(Replay_Load(&reader, &again), LOG_LEVEL_ERROR));
    Reader_Close(&reader);
    CHECK_EQ_INT(again->body_size, m_Body.size);
    CHECK(memcmp(again->body, m_Body.body, m_Body.size) == 0);
    CHECK_EQ_INT(again->stages[2].input_count, 5);
    Replay_Free(again);
    Allocator_Free(&g_HeapAllocator, data, size);
    Allocator_Free(&g_HeapAllocator, built, built_size);
    Replay_Free(file);
}

TEST(the_info_names_the_stages_held_or_the_extra_stage)
{
    const struct {
        int16_t first;
        int16_t last;
        int32_t last_stage;
        const char *line;
    } cases[] = {
        { 2, 4, 4, "Stage 2 \x81` 4\r\n" },
        { 3, 3, 3, "Stage 3\r\n" },
        { 7, 7, 7, "Extra Stage\r\n" },
        { 7, 7, 8, "Extra Stage Clear\r\n" },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        M_StartBody("NAME", cases[i].first == cases[i].last ? 1 : 2);
        M_PutI32(m_Body.body + 0x5c, cases[i].last_stage);
        M_AddStage(cases[i].first, 1, 1, 0);
        if (cases[i].first != cases[i].last) {
            M_AddStage(cases[i].last, 2, 1, 0);
        }
        REPLAY_FILE *file = nullptr;
        CHECK(Result_Log(M_Load(0x72303174, 5, &file), LOG_LEVEL_ERROR));
        size_t size = 0;
        uint8_t *const data = M_Write(file, &size);
        const uint32_t packed_size = M_U32At(data, 0x1c);
        const char *const text = (const char *)data + 0x24 + packed_size + 0xc;
        const char *const rank = strstr(text, "Rank ");
        CHECK(rank != nullptr);
        const char *const line = strchr(rank, '\n') + 1;
        const char *const score = strstr(line, "Score");
        CHECK(score != nullptr);
        CHECK_EQ_INT(score - line, strlen(cases[i].line));
        CHECK(memcmp(line, cases[i].line, strlen(cases[i].line)) == 0);
        Allocator_Free(&g_HeapAllocator, data, size);
        Replay_Free(file);
    }
}

// Runs a calc of the chain with the buttons of word held.
static void M_RunCalc(const uint16_t word)
{
    const BUTTONS_SAMPLE sample = Buttons_DecodeWord(word);
    Buttons_Latch(&sample);
    Buttons_Update();
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
}

// Saves the recording with Replay_Save into a new buffer.
static uint8_t *M_Save(const REPLAY_SAVE_INFO *const info, size_t *const size)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(Result_Log(Replay_Save(&writer, info), LOG_LEVEL_ERROR));
    *size = Writer_Tell(&writer);
    size_t capacity = 0;
    uint8_t *const data = Writer_TakeBuffer(&writer, &capacity);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    return data;
}

static RESULT M_LoadBuffer(
    const uint8_t *const data, const size_t size, REPLAY_FILE **const out)
{
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    const RESULT result = Replay_Load(&reader, out);
    Reader_Close(&reader);
    return result;
}

TEST(a_recorded_stage_saves_its_start_and_inputs)
{
    Chain_Init();
    Session_Reset();
    Session_SetCharacter(CHARACTER_MARISA);
    Session_SetShotType(1);
    Session_SetDifficulty(DIFFICULTY_HARD);
    Session_StartGame(0, 0);
    Random_Seed(0x4321);
    Random_U16();
    const uint16_t seed = g_Random->seed;
    CHECK(Result_Log(Replay_Register(REPLAY_RECORD, nullptr), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_Random->generated, 0);
    Random_U16();
    M_RunCalc(BUTTONS_MASK_shoot);
    Replay_StartStage();
    const uint16_t held = BUTTONS_MASK_shoot | BUTTONS_MASK_menu
        | BUTTONS_MASK_up | BUTTONS_MASK_quit;
    M_RunCalc(held);
    for (int32_t i = 1; i < 31; i++) {
        M_RunCalc(BUTTONS_MASK_focus);
    }
    const REPLAY_SAVE_INFO info = {
        .name = "ABC",
        .date = 1187389820,
        .slowdown = 0.25f,
    };
    size_t size = 0;
    uint8_t *const data = M_Save(&info, &size);
    REPLAY_FILE *file = nullptr;
    CHECK(Result_Log(M_LoadBuffer(data, size, &file), LOG_LEVEL_ERROR));
    CHECK_EQ_STR(file->name, "ABC     ");
    CHECK_EQ_INT(file->date, 1187389820);
    CHECK_EQ_INT(file->character, CHARACTER_MARISA);
    CHECK_EQ_INT(file->shot_type, 1);
    CHECK_EQ_INT(file->difficulty, DIFFICULTY_HARD);
    CHECK_EQ_INT(file->last_stage, STAGE_1);
    CHECK(file->slowdown == 0.25f);
    CHECK_EQ_INT(M_U32At(file->body, 0x4c), 1);
    CHECK_EQ_INT(M_U32At(file->body, 0x14), 0x100003);
    const REPLAY_STAGE *const stage = &file->stages[STAGE_1];
    CHECK(stage->record != nullptr);
    CHECK_EQ_INT(stage->rng_seed, seed);
    CHECK_EQ_INT(stage->input_count, 31);
    CHECK_EQ_INT(M_U32At(stage->record, 8), 31 * REPLAY_INPUT_SIZE + 2);
    CHECK_EQ_INT(M_U32At(stage->record, 0x14), SESSION_FAITH_MIN);
    CHECK_EQ_INT(M_U32At(stage->record, 0x1c), g_Session->player.lives);
    const uint16_t first[3] = {
        BUTTONS_MASK_shoot | BUTTONS_MASK_up,
        BUTTONS_MASK_up,
        0,
    };
    CHECK(memcmp(stage->inputs, first, sizeof(first)) == 0);
    const uint16_t second[3] = {
        BUTTONS_MASK_focus,
        BUTTONS_MASK_focus,
        BUTTONS_MASK_shoot | BUTTONS_MASK_up,
    };
    CHECK(
        memcmp(stage->inputs + REPLAY_INPUT_SIZE, second, sizeof(second)) == 0);
    const uint8_t *const fps = stage->inputs + 31 * REPLAY_INPUT_SIZE;
    CHECK_EQ_INT(fps[0], 60);
    CHECK_EQ_INT(fps[1], 60);
    Replay_Free(file);
    Allocator_Free(&g_HeapAllocator, data, size);

    // A second save counts the inputs again, as the original's does, and
    // the file still loads, with the samples past the counted inputs.
    uint8_t *const twice = M_Save(&info, &size);
    file = nullptr;
    CHECK(Result_Log(M_LoadBuffer(twice, size, &file), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(file->stages[STAGE_1].input_count, 62);
    CHECK_EQ_INT(file->stages[STAGE_1].fps_count, 0);
    Replay_Free(file);
    Allocator_Free(&g_HeapAllocator, twice, size);
    Replay_Discard();
    Chain_Shutdown();
}

TEST(a_long_name_fails_to_save)
{
    Chain_Init();
    Session_Reset();
    CHECK(Result_Log(Replay_Register(REPLAY_RECORD, nullptr), LOG_LEVEL_ERROR));
    const REPLAY_SAVE_INFO info = { .name = "ABCDEFGHI" };
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(!Result_Ignore(Replay_Save(&writer, &info)));
    CHECK(Result_Ignore(Writer_Close(&writer)));
    Replay_Discard();
    Chain_Shutdown();
}

TEST(the_replays_of_the_original_load_and_summarize)
{
    const char *const dir = getenv("TH10_REPLAYS");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH10_REPLAYS names no folder of th10 replays");
    }
    FILE_LIST list;
    CHECK(Result_Log(
        File_ListDir(dir, &g_HeapAllocator, &list), LOG_LEVEL_ERROR));
    int32_t count = 0;
    for (int32_t i = 0; i < list.count; i++) {
        const char *const name = list.items[i];
        const size_t length = strlen(name);
        if (length < 4 || strcmp(name + length - 4, ".rpy") != 0) {
            continue;
        }
        char path[1100];
        snprintf(path, sizeof(path), "%s/%s", dir, name);
        READER reader;
        CHECK(IS_OK(Reader_OpenFile(&reader, path)));
        REPLAY_FILE *file = nullptr;
        CHECK(Result_Log(Replay_Load(&reader, &file), LOG_LEVEL_ERROR));
        Reader_Close(&reader);
        if (file == nullptr) {
            continue;
        }
        REPLAY_SUMMARY summary;
        Replay_Summarize(file, &summary);
        int32_t stages = 0;
        for (int32_t s = 0; s < REPLAY_STAGE_SLOTS; s++) {
            stages += summary.stages[s] ? 1 : 0;
        }
        CHECK(stages > 0);
        CHECK(summary.difficulty >= 0 && summary.difficulty <= 4);
        CHECK(summary.character >= 0 && summary.character <= 1);
        CHECK(summary.shot_type >= 0 && summary.shot_type <= 2);
        Replay_Free(file);
        count++;
    }
    File_FreeList(&list);
    CHECK(count > 0);
    printf("%d replays\n", count);
}

// Holds the play buttons of a calc.
typedef struct {
    uint16_t word;
    uint16_t pressed;
    uint16_t released;
} M_PLAYED;

#define M_ROUND_TRIP_CALCS 70
#define M_ROUND_TRIP_PATH "replay/th10_01.rpy"

// Returns the live buttons of calc i of the round trip's recording.
static uint16_t M_RoundTripWord(const int32_t i)
{
    const uint16_t words[] = {
        BUTTONS_MASK_shoot,
        BUTTONS_MASK_shoot | BUTTONS_MASK_left,
        BUTTONS_MASK_focus | BUTTONS_MASK_up | BUTTONS_MASK_menu,
        0,
        BUTTONS_MASK_bomb | BUTTONS_MASK_skip,
    };
    return words[(i * 7 / 3) % (int32_t)ARRAY_SIZE(words)];
}

// Returns a player state with a distinct value in each point.
static PLAYER_SNAPSHOT M_RoundTripPlayer(void)
{
    PLAYER_SNAPSHOT snapshot = { .pos = { -8881, 36784 }, .focused = true };
    for (int32_t i = 0; i < PLAYER_HISTORY_COUNT; i++) {
        snapshot.history[i] = (PLAYER_POINT) { i * 100, -i * 50 };
    }
    for (int32_t i = 0; i < PLAYER_OPTION_POINTS; i++) {
        for (int32_t j = 0; j < PLAYER_OPTION_COUNT; j++) {
            snapshot.options[i][j] = (PLAYER_POINT) { i * 1000 + j, -j };
        }
    }
    return snapshot;
}

TEST(a_saved_recording_plays_back_its_start_and_inputs)
{
    Chain_Init();
    // A played stage start spawns the player's option sprites.
    Anm_Init(&g_HeapAllocator);
    Session_Reset();
    Session_SetCharacter(CHARACTER_MARISA);
    Session_SetShotType(2);
    Session_SetDifficulty(DIFFICULTY_LUNATIC);
    Session_SetStage(STAGE_3);
    Session_StartGame(0, 0);
    Random_Seed(0x1234);
    const uint16_t seed = g_Random->seed;
    CHECK(Result_Log(Replay_Register(REPLAY_RECORD, nullptr), LOG_LEVEL_ERROR));
    SESSION start = *g_Session;
    start.score.value = 123456;
    start.player.power = 87;
    start.player.lives = 4;
    start.player.continues = 2;
    start.faith.value = 76540;
    FrameTimer_Set(&start.faith.gauge, 333);
    start.rank = 17;
    Session_Restore(&start);
    const PLAYER_SNAPSHOT player = M_RoundTripPlayer();
    Player_RestoreSnapshot(&player);
    Replay_StartStage();
    M_PLAYED recorded[M_ROUND_TRIP_CALCS];
    for (int32_t i = 0; i < M_ROUND_TRIP_CALCS; i++) {
        M_RunCalc(M_RoundTripWord(i));
        recorded[i] = (M_PLAYED) {
            g_PlayButtons->word,
            g_PlayButtons->pressed,
            g_PlayButtons->released,
        };
        CHECK_EQ_INT(recorded[i].word, g_Buttons->word & BUTTONS_MASK_play);
    }
    const REPLAY_SAVE_INFO info = { .name = "ROUND", .date = 1187389820 };
    size_t size = 0;
    uint8_t *const data = M_Save(&info, &size);
    Replay_Discard();
    ReplayFiles_Add(M_ROUND_TRIP_PATH, Mem_Dup(data, size), size);
    Allocator_Free(&g_HeapAllocator, data, size);

    Session_Reset();
    Session_SetStage(STAGE_3);
    Session_StartGame(0, 0);
    Random_Seed(0x9999);
    CHECK(!Result_Ignore(Replay_Register(REPLAY_PLAY, "replay/th10_02.rpy")));
    Replay_Discard();
    CHECK(Result_Log(
        Replay_Register(REPLAY_PLAY, M_ROUND_TRIP_PATH), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_Session->run.character, CHARACTER_MARISA);
    CHECK_EQ_INT(g_Session->run.shot_type, 2);
    CHECK_EQ_INT(g_Session->run.difficulty, DIFFICULTY_LUNATIC);
    CHECK_EQ_INT(g_Session->score.value, 123456);
    CHECK_EQ_INT(g_Session->player.power, 87);
    CHECK_EQ_INT(g_Session->player.lives, 4);
    CHECK_EQ_INT(g_Session->player.continues, 2);
    CHECK_EQ_INT(g_Session->faith.value, 76540);
    CHECK_EQ_INT(g_Session->faith.gauge.current, 333);
    CHECK_EQ_INT(g_Session->rank, 17);
    CHECK_EQ_INT(g_Random->seed, seed);
    CHECK_EQ_INT(g_Random->generated, 0);
    CHECK(!Replay_HasPlayedStage());
    // The port's configuration keeps the faith gauge off the player.
    CHECK(!Replay_ShowsPlayerFaithGauge());
    const PLAYER_SNAPSHOT moved = { .pos = { 100, 200 } };
    Player_RestoreSnapshot(&moved);
    // The stage start puts the player back where the recording kept it,
    // and Marisa C's options hold their place on their targets.
    Replay_StartStage();
    PLAYER_SNAPSHOT played;
    Player_TakeSnapshot(&played);
    CHECK_EQ_INT(played.pos.x, player.pos.x);
    CHECK_EQ_INT(played.pos.y, player.pos.y);
    CHECK(g_Player->pos.x == (float)player.pos.x * 0.01f);
    CHECK(played.focused);
    CHECK(!memcmp(played.history, player.history, sizeof(played.history)));
    for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
        CHECK_EQ_INT(played.options[1][i].x, player.options[1][i].x);
        CHECK_EQ_INT(played.options[2][i].x, player.options[2][i].x);
        CHECK_EQ_INT(played.options[3][i].x, player.options[0][i].x);
        CHECK(!g_Player->options[i].jump);
    }
    for (int32_t i = 0; i < M_ROUND_TRIP_CALCS; i++) {
        CHECK(!Replay_HasPlayedStage());
        M_RunCalc(BUTTONS_MASK_right);
        CHECK_EQ_INT(g_PlayButtons->word, recorded[i].word);
        CHECK_EQ_INT(g_PlayButtons->pressed, recorded[i].pressed);
        CHECK_EQ_INT(g_PlayButtons->released, recorded[i].released);
    }
    CHECK(Replay_HasPlayedStage());
    M_RunCalc(BUTTONS_MASK_right);
    CHECK_EQ_INT(g_PlayButtons->word, 0);
    CHECK_EQ_INT(g_PlayButtons->pressed, 0);

    // Another stage of the session fails: the replay holds only stage 3.
    Session_SetStage(STAGE_4);
    CHECK(!Result_Ignore(Replay_Register(REPLAY_PLAY, M_ROUND_TRIP_PATH)));
    CHECK(!Replay_HasPlayedStage());
    Replay_Discard();
    ReplayFiles_Clear();
    Anm_Shutdown();
    Chain_Shutdown();
}

TEST(the_stage_starting_a_flagged_replay_shows_the_player_faith_gauge)
{
    Chain_Init();
    Session_Reset();
    M_StartBody("Gauge", 2);
    M_PutI32(m_Body.body + 0x44, 0x180);
    M_AddStage(STAGE_1, 0, 2, 0);
    M_AddStage(STAGE_2, 0, 2, 0);
    size_t size = 0;
    uint8_t *const data = M_Build(0x72303174, 5, &size);
    ReplayFiles_Add(M_ROUND_TRIP_PATH, Mem_Dup(data, size), size);
    REPLAY_FILE *file = nullptr;
    CHECK(Result_Log(M_LoadBuffer(data, size, &file), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(file->config_flags, 0x180);
    Replay_Free(file);
    Allocator_Free(&g_HeapAllocator, data, size);
    CHECK(!Replay_ShowsPlayerFaithGauge());
    CHECK(Result_Log(
        Replay_Register(REPLAY_PLAY, M_ROUND_TRIP_PATH), LOG_LEVEL_ERROR));
    CHECK(Replay_ShowsPlayerFaithGauge());
    // The next stage's game runs on the game's own configuration.
    Session_SetStage(STAGE_2);
    CHECK(Result_Log(
        Replay_Register(REPLAY_PLAY, M_ROUND_TRIP_PATH), LOG_LEVEL_ERROR));
    CHECK(!Replay_ShowsPlayerFaithGauge());
    Replay_Discard();
    CHECK(Result_Log(
        Replay_Register(REPLAY_PLAY, M_ROUND_TRIP_PATH), LOG_LEVEL_ERROR));
    CHECK(Replay_ShowsPlayerFaithGauge());
    Replay_Discard();
    CHECK(!Replay_ShowsPlayerFaithGauge());
    ReplayFiles_Clear();
    Chain_Shutdown();
}

TEST(a_live_stage_takes_the_state_of_a_stage_record)
{
    Chain_Init();
    // A put stage start spawns the player's option sprites.
    Anm_Init(&g_HeapAllocator);
    Session_Reset();
    Session_SetStage(STAGE_2);
    Session_StartGame(0, 0);
    Random_Seed(0x4321);
    const uint16_t seed = g_Random->seed;
    CHECK(Result_Log(Replay_Register(REPLAY_RECORD, nullptr), LOG_LEVEL_ERROR));
    SESSION kept = *g_Session;
    kept.score.value = 160506;
    kept.player.power = 46;
    kept.player.lives = 3;
    kept.player.continues = 1;
    kept.player.extends = 2;
    kept.faith.value = 13892;
    FrameTimer_Set(&kept.faith.gauge, 130);
    kept.rank = 772;
    Session_Restore(&kept);
    const PLAYER_SNAPSHOT player = M_RoundTripPlayer();
    Player_RestoreSnapshot(&player);
    Replay_StartStage();
    const REPLAY_SAVE_INFO info = { .name = "STATES", .date = 1187389820 };
    size_t size = 0;
    uint8_t *const data = M_Save(&info, &size);
    Replay_Discard();
    REPLAY_FILE *file = nullptr;
    CHECK(Result_Log(M_LoadBuffer(data, size, &file), LOG_LEVEL_ERROR));

    // A live run of stage 2 stands elsewhere with other counters.
    Session_Reset();
    Session_SetStage(STAGE_2);
    Session_StartGame(0, 0);
    Random_Seed(0x5678);
    CHECK(Result_Log(Replay_Register(REPLAY_RECORD, nullptr), LOG_LEVEL_ERROR));
    (void)Random_U16();
    const PLAYER_SNAPSHOT moved = { .pos = { 100, 200 } };
    Player_RestoreSnapshot(&moved);
    Replay_PutStage(file);
    CHECK_EQ_INT(g_Session->score.value, 160506);
    CHECK_EQ_INT(g_Session->player.power, 46);
    CHECK_EQ_INT(g_Session->player.lives, 3);
    CHECK_EQ_INT(g_Session->player.continues, 1);
    CHECK_EQ_INT(g_Session->player.extends, 2);
    CHECK_EQ_INT(g_Session->faith.value, 13892);
    CHECK_EQ_INT(g_Session->faith.gauge.current, 130);
    CHECK_EQ_INT(g_Session->rank, 772);
    // The seed differed, so it is the record's with a new count.
    CHECK_EQ_INT(g_Random->seed, seed);
    CHECK_EQ_INT(g_Random->generated, 0);
    PLAYER_SNAPSHOT put;
    Player_TakeSnapshot(&put);
    CHECK_EQ_INT(put.pos.x, player.pos.x);
    CHECK_EQ_INT(put.pos.y, player.pos.y);
    CHECK(put.focused);
    CHECK(!memcmp(put.history, player.history, sizeof(put.history)));
    for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
        CHECK_EQ_INT(put.options[0][i].x, player.options[0][i].x);
        CHECK_EQ_INT(put.options[3][i].x, player.options[3][i].x);
    }
    // Equal values are put again too: the seed's count and the gauge's
    // previous count and fraction restart.
    (void)Random_U16();
    Random_RestoreSeed(seed);
    SESSION ticked = *g_Session;
    ticked.faith.gauge.previous = 131;
    ticked.faith.gauge.elapsed = 130.5f;
    Session_Restore(&ticked);
    Replay_PutStage(file);
    CHECK_EQ_INT(g_Random->generated, 0);
    CHECK_EQ_INT(g_Session->faith.gauge.previous, 129);
    CHECK(g_Session->faith.gauge.elapsed == 130.0f);
    // The run stays live: its recording keeps the put state.
    Replay_StartStage();
    CHECK(!Replay_HasPlayedStage());

    // A replay without the session's stage changes nothing.
    Session_SetStage(STAGE_4);
    Replay_PutStage(file);
    CHECK_EQ_INT(g_Session->score.value, 160506);
    Replay_Free(file);
    Allocator_Free(&g_HeapAllocator, data, size);
    Replay_Discard();
    Anm_Shutdown();
    Chain_Shutdown();
}

TEST(skip_held_runs_four_calcs_a_frame_of_playback)
{
    Chain_Init();
    // A played stage start spawns the player's option sprites.
    Anm_Init(&g_HeapAllocator);
    Session_Reset();
    CHECK(Result_Log(Replay_Register(REPLAY_RECORD, nullptr), LOG_LEVEL_ERROR));
    Replay_StartStage();
    for (int32_t i = 0; i < 40; i++) {
        M_RunCalc(BUTTONS_MASK_shoot);
    }
    const REPLAY_SAVE_INFO info = { .name = "SKIP" };
    size_t size = 0;
    uint8_t *const data = M_Save(&info, &size);
    Replay_Discard();
    ReplayFiles_Add(M_ROUND_TRIP_PATH, Mem_Dup(data, size), size);
    Allocator_Free(&g_HeapAllocator, data, size);
    CHECK(Result_Log(
        Replay_Register(REPLAY_PLAY, M_ROUND_TRIP_PATH), LOG_LEVEL_ERROR));
    // The frame rate shows only from the stage start.
    const int32_t strings = g_AsciiText->string_count;
    Chain_RunDraw();
    CHECK_EQ_INT(g_AsciiText->string_count, strings);
    Replay_StartStage();
    Chain_RunDraw();
    CHECK_EQ_INT(g_AsciiText->string_count, strings + 1);
    M_RunCalc(0);
    M_RunCalc(BUTTONS_MASK_skip);
    M_RunCalc(BUTTONS_MASK_skip);
    CHECK(!Replay_HasPlayedStage());
    // A calc without skip plays 1 input and 2 with it play 7: 32 are left.
    for (int32_t i = 0; i < 31; i++) {
        M_RunCalc(0);
        CHECK(!Replay_HasPlayedStage());
    }
    M_RunCalc(0);
    CHECK(Replay_HasPlayedStage());
    Replay_Discard();
    ReplayFiles_Clear();
    Anm_Shutdown();
    Chain_Shutdown();
}

TEST(a_cleared_stage_records_and_plays_its_last_inputs)
{
    Chain_Init();
    // A played stage start spawns the player's option sprites.
    Anm_Init(&g_HeapAllocator);
    Session_Reset();
    Session_SetStage(STAGE_1);
    Session_StartGame(0, 0);
    // Stage 1 records 2 calcs, then after its clear the 4 calcs until
    // stage 2 starts; stage 2 records its own from its start.
    const uint16_t words[] = {
        BUTTONS_MASK_shoot, BUTTONS_MASK_left, BUTTONS_MASK_right,
        BUTTONS_MASK_up,    BUTTONS_MASK_down, BUTTONS_MASK_focus,
    };
    CHECK(Result_Log(Replay_Register(REPLAY_RECORD, nullptr), LOG_LEVEL_ERROR));
    Replay_StartStage();
    M_RunCalc(words[0]);
    M_RunCalc(words[1]);
    Session_SetStageCleared(true);
    Session_SetStage(STAGE_2);
    CHECK(Result_Log(Replay_Register(REPLAY_RECORD, nullptr), LOG_LEVEL_ERROR));
    for (size_t i = 2; i < ARRAY_SIZE(words); i++) {
        M_RunCalc(words[i]);
    }
    Replay_StartStage();
    for (int32_t i = 0; i < 3; i++) {
        M_RunCalc(BUTTONS_MASK_bomb);
    }
    Session_SetStageCleared(false);
    const REPLAY_SAVE_INFO info = { .name = "CLEARED" };
    size_t size = 0;
    uint8_t *const data = M_Save(&info, &size);
    Replay_Discard();
    REPLAY_FILE *file = nullptr;
    CHECK(Result_Log(M_LoadBuffer(data, size, &file), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(file->stages[STAGE_1].input_count, ARRAY_SIZE(words));
    CHECK_EQ_INT(file->stages[STAGE_2].input_count, 3);
    Replay_Free(file);
    ReplayFiles_Add(M_ROUND_TRIP_PATH, Mem_Dup(data, size), size);
    Allocator_Free(&g_HeapAllocator, data, size);

    // The first stage plays no inputs until it starts, then 2 of its own.
    Session_Reset();
    Session_SetStage(STAGE_1);
    Session_StartGame(0, 0);
    CHECK(Result_Log(
        Replay_Register(REPLAY_PLAY, M_ROUND_TRIP_PATH), LOG_LEVEL_ERROR));
    M_RunCalc(BUTTONS_MASK_shoot);
    CHECK_EQ_INT(g_PlayButtons->word, 0);
    Replay_StartStage();
    M_RunCalc(0);
    CHECK_EQ_INT(g_PlayButtons->word, words[0]);
    M_RunCalc(0);
    CHECK_EQ_INT(g_PlayButtons->word, words[1]);

    // The calc that ends stage 1 plays one input outside the chain.
    Replay_Step();
    CHECK_EQ_INT(g_PlayButtons->word, words[2]);

    // The cleared stage's last inputs play on into stage 2, one a calc
    // with skip held, without the frame rate, and stage 1's end does not
    // end the replay.
    Session_SetStageCleared(true);
    Session_SetStage(STAGE_2);
    CHECK(Result_Log(
        Replay_Register(REPLAY_PLAY, M_ROUND_TRIP_PATH), LOG_LEVEL_ERROR));
    const int32_t strings = g_AsciiText->string_count;
    Chain_RunDraw();
    CHECK_EQ_INT(g_AsciiText->string_count, strings);
    for (size_t i = 3; i < ARRAY_SIZE(words); i++) {
        M_RunCalc(BUTTONS_MASK_skip);
        CHECK_EQ_INT(g_PlayButtons->word, words[i]);
        CHECK(!Replay_HasPlayedStage());
    }
    M_RunCalc(0);
    CHECK_EQ_INT(g_PlayButtons->word, 0);
    CHECK(!Replay_HasPlayedStage());

    // Stage 2's start plays its own inputs and shows the frame rate.
    Replay_StartStage();
    Chain_RunDraw();
    CHECK_EQ_INT(g_AsciiText->string_count, strings + 1);
    for (int32_t i = 0; i < 3; i++) {
        CHECK(!Replay_HasPlayedStage());
        M_RunCalc(0);
        CHECK_EQ_INT(g_PlayButtons->word, BUTTONS_MASK_bomb);
    }
    CHECK(Replay_HasPlayedStage());
    Session_SetStageCleared(false);
    Replay_Discard();
    ReplayFiles_Clear();
    Anm_Shutdown();
    Chain_Shutdown();
}
