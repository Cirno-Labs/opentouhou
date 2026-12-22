#include "tests/test.h"
#include "th10/replay.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/io/file.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "stg/crypt.h"
#include "stg/lzss.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
