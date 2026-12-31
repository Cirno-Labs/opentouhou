#include "tests/test.h"
#include "tests/th11/th11_data.h"
#include "th11/data.h"
#include "th11/replay.h"

#include "core/archive.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "stg/crypt.h"
#include "stg/lzss.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const uint8_t *data;
    bool closed;
} M_FAILING_SOURCE;

static RESULT M_FailPayloadRead(
    void *user, size_t offset, void *out, size_t size);
static void M_CloseFailingSource(void *user);

static WRITER m_Body;
static const READER_SOURCE_FUNCS m_FailingFuncs = {
    .read_at = M_FailPayloadRead,
    .close = M_CloseFailingSource,
};

static RESULT M_FailPayloadRead(
    void *const user, const size_t offset, void *const out, const size_t size)
{
    const M_FAILING_SOURCE *const source = user;
    FAIL_IF(offset >= 0x24, "payload read failed");
    memcpy(out, source->data + offset, size);
    return OK;
}

static void M_CloseFailingSource(void *const user)
{
    M_FAILING_SOURCE *const source = user;
    source->closed = true;
}

static void M_PutI32(const size_t at, const int32_t value)
{
    const size_t end = Writer_Tell(&m_Body);
    Writer_Seek(&m_Body, at);
    Writer_WriteI32(&m_Body, value);
    Writer_Seek(&m_Body, end);
}

static void M_Start(const char *const name, const int32_t stages)
{
    CHECK(Result_Ignore(Writer_Close(&m_Body)));
    Writer_OpenBuffer(&m_Body, &g_HeapAllocator, nullptr);
    for (int32_t i = 0; i < 0x70; i++) {
        Writer_WriteU8(&m_Body, 0);
    }
    char *bytes = nullptr;
    CHECK(Result_Ignore(Cp932_Encode(name, strlen(name), &bytes)));
    const size_t length = strlen(bytes);
    CHECK(length <= 8);
    Writer_Seek(&m_Body, 0);
    Writer_WriteBytes(&m_Body, bytes, length);
    for (size_t i = length; i < 8; i++) {
        Writer_WriteU8(&m_Body, ' ');
    }
    Mem_Free(bytes);
    Writer_Seek(&m_Body, 0xc);
    Writer_WriteI64(&m_Body, INT64_C(4102444800));
    Writer_WriteI32(&m_Body, 19946026);
    Writer_Seek(&m_Body, 0x50);
    Writer_WriteU32(&m_Body, 0x11220300);
    Writer_WriteF32(&m_Body, 1.5f);
    Writer_WriteI32(&m_Body, stages);
    Writer_WriteI32(&m_Body, 1);
    Writer_WriteI32(&m_Body, 2);
    Writer_WriteI32(&m_Body, 3);
    Writer_WriteI32(&m_Body, 8);
    Writer_WriteI32(&m_Body, 7);
}

static void M_AddStage(
    const int16_t number, const int32_t score, const int32_t digit,
    const int32_t inputs, const int32_t samples)
{
    const size_t at = Writer_Tell(&m_Body);
    Writer_WriteI16(&m_Body, number);
    Writer_WriteU16(&m_Body, (uint16_t)(0x1200 + number));
    Writer_WriteI32(&m_Body, inputs);
    Writer_WriteI32(&m_Body, inputs * REPLAY_INPUT_SIZE + samples);
    Writer_WriteI32(&m_Body, score);
    while (Writer_Tell(&m_Body) < at + 0x28) {
        Writer_WriteU8(&m_Body, 0x5a);
    }
    Writer_WriteI32(&m_Body, digit);
    while (Writer_Tell(&m_Body) < at + 0x3c) {
        Writer_WriteU8(&m_Body, 0xa5);
    }
    for (uint32_t i = 0; i < 20; i++) {
        Writer_WriteU32(&m_Body, i * UINT32_C(0xdeaddead));
    }
    Writer_WriteU32(&m_Body, 0x80000001);
    for (int32_t i = 0; i < inputs; i++) {
        Writer_WriteU16(&m_Body, i == 0 ? 0xffff : (uint16_t)i);
        Writer_WriteU16(&m_Body, i == 0 ? 0xffff : 0x400);
        Writer_WriteU16(&m_Body, i == 0 ? 0xffff : 0x20);
    }
    for (int32_t i = 0; i < samples; i++) {
        Writer_WriteU8(&m_Body, (uint8_t)(60 - i));
    }
}

static uint8_t *M_CopyBodyBytes(size_t *const size)
{
    const size_t position = Writer_Tell(&m_Body);
    uint8_t *const bytes = Writer_TakeBuffer(&m_Body, size);
    Writer_WriteBytes(&m_Body, bytes, *size);
    Writer_Seek(&m_Body, position);
    return bytes;
}

static bool M_MatchesBody(const REPLAY_FILE *const file)
{
    size_t size;
    uint8_t *const bytes = M_CopyBodyBytes(&size);
    const bool matches =
        file->body_size == size && memcmp(file->body, bytes, size) == 0;
    Allocator_Free(&g_HeapAllocator, bytes, size);
    return matches;
}

static uint8_t *M_Build(size_t *const size)
{
    size_t body_size;
    uint8_t *const body = M_CopyBodyBytes(&body_size);
    WRITER packer;
    Writer_OpenBuffer(&packer, &g_HeapAllocator, nullptr);
    Lzss_Encode(body, body_size, &packer);
    Allocator_Free(&g_HeapAllocator, body, body_size);
    size_t packed_size;
    uint8_t *const packed = Writer_TakeBuffer(&packer, &packed_size);
    CHECK(Result_Ignore(Writer_Close(&packer)));
    uint8_t *const once = Mem_Alloc(packed_size);
    uint8_t *const twice = Mem_Alloc(packed_size);
    const CRYPT_KEY inner = { 0x3d, 0x7a, 0x40, (int32_t)packed_size };
    const CRYPT_KEY outer = { 0xaa, 0xe1, 0x800, (int32_t)packed_size };
    Crypt_Encrypt(packed, packed_size, &inner, once);
    Crypt_Encrypt(once, packed_size, &outer, twice);
    Allocator_Free(&g_HeapAllocator, packed, packed_size);
    Mem_Free(once);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Writer_WriteU32(&writer, 0x72313174);
    Writer_WriteU16(&writer, 4);
    for (int32_t i = 0; i < 0x16; i++) {
        Writer_WriteU8(&writer, (uint8_t)(i + 1));
    }
    Writer_WriteU32(&writer, (uint32_t)packed_size);
    Writer_WriteU32(&writer, (uint32_t)body_size);
    Writer_WriteBytes(&writer, twice, packed_size);
    Mem_Free(twice);
    uint8_t *const data = Writer_TakeBuffer(&writer, size);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    return data;
}

static RESULT M_Read(
    const uint8_t *const data, const size_t size, REPLAY_FILE **const out)
{
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    const RESULT result = Replay_Load(&reader, out);
    Reader_Close(&reader);
    return result;
}

static RESULT M_Load(REPLAY_FILE **const out)
{
    size_t size;
    uint8_t *const data = M_Build(&size);
    const RESULT result = M_Read(data, size, out);
    Allocator_Free(&g_HeapAllocator, data, size);
    return result;
}

static RESULT M_Write(
    const REPLAY_FILE *const file, uint8_t **const data, size_t *const size)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    const RESULT result = Replay_Write(&writer, file);
    *data = Writer_TakeBuffer(&writer, size);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    return result;
}

static void M_RoundTrip(const REPLAY_FILE *const original)
{
    uint8_t *data;
    size_t size;
    CHECK(Result_Log(M_Write(original, &data, &size), LOG_LEVEL_ERROR));
    REPLAY_FILE *copy = nullptr;
    CHECK(Result_Log(M_Read(data, size, &copy), LOG_LEVEL_ERROR));
    if (copy != nullptr) {
        CHECK_EQ_INT(copy->body_size, original->body_size);
        CHECK(memcmp(copy->body, original->body, original->body_size) == 0);
        REPLAY_SUMMARY first;
        REPLAY_SUMMARY second;
        Replay_Summarize(original, &first);
        Replay_Summarize(copy, &second);
        CHECK(memcmp(&first, &second, sizeof(first)) == 0);
        Replay_Free(copy);
    }
    Allocator_Free(&g_HeapAllocator, data, size);
}

TEST(loads_metadata_stage_views_and_score_digits)
{
    M_Start("Halbarad", 3);
    M_AddStage(1, 0, 1, 3, 5);
    M_AddStage(2, 1324025, 2, 2, 0);
    M_AddStage(3, 4193910, 3, 0, 7);
    REPLAY_FILE *file = nullptr;
    CHECK(Result_Log(M_Load(&file), LOG_LEVEL_ERROR));
    CHECK_EQ_STR(file->name, "Halbarad");
    CHECK(file->date == INT64_C(4102444800));
    CHECK_EQ_INT(file->score, 19946026);
    CHECK_EQ_INT(file->score_digit, 7);
    CHECK(file->slowdown == 1.5f);
    CHECK_EQ_INT(file->character, 1);
    CHECK_EQ_INT(file->partner, 2);
    CHECK_EQ_INT(file->difficulty, 3);
    CHECK_EQ_INT(file->last_stage, 8);
    CHECK_EQ_INT(file->config_flags, 0x11220300);
    CHECK_EQ_INT(file->stages[1].rng_seed, 0x1201);
    CHECK_EQ_INT(file->stages[2].score_digit, 2);
    CHECK_EQ_INT(file->stages[1].fps_count, 5);
    CHECK_EQ_INT(file->stages[2].fps_count, 0);
    CHECK_EQ_INT(file->stages[1].fps[0], 60);
    CHECK(file->stages[0].record == nullptr);
    CHECK(M_MatchesBody(file));
    M_RoundTrip(file);
    Replay_Free(file);
}

TEST(summary_uses_the_next_contiguous_stage_and_final_score_for_gaps)
{
    M_Start("Summary", 3);
    M_AddStage(1, 10, 1, 0, 0);
    M_AddStage(3, 30, 3, 0, 0);
    M_AddStage(4, 40, 4, 0, 0);
    REPLAY_FILE *file = nullptr;
    CHECK(Result_Ignore(M_Load(&file)));
    REPLAY_SUMMARY summary;
    Replay_Summarize(file, &summary);
    CHECK(summary.stages[1] && summary.stages[3] && summary.stages[4]);
    CHECK(!summary.stages[2]);
    CHECK_EQ_INT(summary.stage_scores[1], file->score);
    CHECK_EQ_INT(summary.stage_score_digits[1], 7);
    CHECK_EQ_INT(summary.stage_scores[3], 40);
    CHECK_EQ_INT(summary.stage_score_digits[3], 4);
    Replay_Free(file);
}

TEST(signed_dates_and_eight_cp932_bytes_do_not_use_the_name_padding)
{
    M_Start("東方地霊", 0);
    Writer_Seek(&m_Body, 0xc);
    Writer_WriteI64(&m_Body, -INT64_C(2208988800));
    Writer_Seek(&m_Body, 0xa);
    Writer_WriteU8(&m_Body, 1);
    REPLAY_FILE *file = nullptr;
    CHECK(Result_Ignore(M_Load(&file)));
    CHECK_EQ_STR(file->name, "東方地霊");
    CHECK(file->date == -INT64_C(2208988800));
    Replay_Free(file);
}

TEST(write_edits_metadata_and_preserves_every_other_payload_byte)
{
    M_Start("Original", 1);
    M_AddStage(7, 42, 3, 1, 0);
    REPLAY_FILE *file = nullptr;
    CHECK(Result_Ignore(M_Load(&file)));
    strcpy(file->name, "新規名前");
    file->date = INT64_C(2840140800);
    file->score = 54321;
    file->score_digit = 4;
    file->slowdown = 2.25f;
    file->character = 0;
    file->partner = 1;
    file->difficulty = 4;
    file->last_stage = 7;
    file->config_flags = 0xabcdef00;
    uint8_t *data;
    size_t size;
    CHECK(Result_Ignore(M_Write(file, &data, &size)));
    REPLAY_FILE *copy = nullptr;
    CHECK(Result_Ignore(M_Read(data, size, &copy)));
    CHECK_EQ_STR(copy->name, "新規名前");
    CHECK(copy->date == file->date);
    CHECK_EQ_INT(copy->score, 54321);
    CHECK_EQ_INT(copy->score_digit, 4);
    CHECK(copy->slowdown == 2.25f);
    CHECK_EQ_INT(copy->config_flags, 0xabcdef00);
    CHECK(
        memcmp(copy->body + 0x70, file->body + 0x70, file->body_size - 0x70)
        == 0);
    CHECK(memcmp(copy->body + 0x18, file->body + 0x18, 0x38) == 0);
    CHECK(M_MatchesBody(file));
    Replay_Free(copy);
    Replay_Free(file);
    Allocator_Free(&g_HeapAllocator, data, size);
}

TEST(user_sections_are_cp932_terminated_and_four_byte_aligned)
{
    M_Start("TestName", 1);
    M_AddStage(7, 20, 1, 1, 0);
    REPLAY_FILE *file = nullptr;
    CHECK(Result_Ignore(M_Load(&file)));
    uint8_t *data;
    size_t size;
    CHECK(Result_Ignore(M_Write(file, &data, &size)));
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    Reader_Seek(&reader, 0xc);
    const uint32_t end = Reader_ReadU32(&reader);
    Reader_Seek(&reader, end);
    for (uint32_t kind = 0; kind < 2; kind++) {
        const size_t at = Reader_Tell(&reader);
        CHECK_EQ_INT(Reader_ReadU32(&reader), 0x52455355);
        const uint32_t bytes = Reader_ReadU32(&reader);
        CHECK_EQ_INT(bytes % 4, 0);
        CHECK_EQ_INT(Reader_ReadU32(&reader), kind);
        const char *const text = (const char *)data + Reader_Tell(&reader);
        CHECK(memchr(text, 0, bytes - 12) != nullptr);
        char *utf8 = nullptr;
        CHECK(Result_Ignore(Cp932_Decode(text, strlen(text), &utf8)));
        if (kind == 0) {
            CHECK(
                strstr(utf8, "東方地霊殿 リプレイファイル情報\r\n") != nullptr);
            CHECK(strstr(utf8, "Chara MarisaC\r\nRank Lunatic\r\n") != nullptr);
            CHECK(strstr(utf8, "Extra Stage Clear\r\n") != nullptr);
        } else {
            CHECK_EQ_STR(utf8, "コメントを書けます");
        }
        Mem_Free(utf8);
        Reader_Seek(&reader, at + bytes);
    }
    CHECK_EQ_INT(Reader_Tell(&reader), size);
    Reader_Close(&reader);
    Replay_Free(file);
    Allocator_Free(&g_HeapAllocator, data, size);
}

TEST(stage_count_reads_only_added_stages_and_a_duplicate_slot_keeps_the_last)
{
    M_Start("CountCap", 8);
    for (int16_t i = 1; i <= 6; i++) {
        M_AddStage(i, i, i, 0, 0);
    }
    REPLAY_FILE *file = nullptr;
    CHECK(Result_Ignore(M_Load(&file)));
    CHECK(file->stages[6].record != nullptr);
    CHECK(file->stages[7].record == nullptr);
    Replay_Free(file);
    M_Start("DupeSlot", 2);
    M_AddStage(0, 1, 1, 0, 0);
    M_AddStage(0, 2, 2, 0, 0);
    CHECK(Result_Ignore(M_Load(&file)));
    CHECK_EQ_INT(file->stages[0].score, 2);
    Replay_Free(file);
}

TEST(truncated_headers_and_wrong_magic_or_version_leave_no_file)
{
    M_Start("BadHeads", 0);
    size_t size;
    uint8_t *data = M_Build(&size);
    for (size_t length = 0; length < 0x24; length++) {
        REPLAY_FILE *file = (REPLAY_FILE *)1;
        CHECK(!Result_Ignore(M_Read(data, length, &file)));
        CHECK(file == nullptr);
    }
    data[0] = 0;
    REPLAY_FILE *file = nullptr;
    CHECK(!Result_Ignore(M_Read(data, size, &file)));
    data[0] = 't';
    data[4] = 5;
    CHECK(!Result_Ignore(M_Read(data, size, &file)));
    Allocator_Free(&g_HeapAllocator, data, size);
    Replay_Free(nullptr);
}

TEST(malformed_stage_counts_records_and_streams_fail_without_overreads)
{
    const int32_t values[] = { -1, 8, INT32_MAX };
    for (size_t i = 0; i < ARRAY_SIZE(values); i++) {
        M_Start("BadStage", 1);
        M_AddStage(1, 0, 0, 1, 0);
        M_PutI32(0x70 + 4, values[i]);
        REPLAY_FILE *file = nullptr;
        CHECK(!Result_Ignore(M_Load(&file)));
        CHECK(file == nullptr);
    }
    M_Start("BadStage", -1);
    REPLAY_FILE *file = nullptr;
    CHECK(!Result_Ignore(M_Load(&file)));
    M_Start("BadStage", 1);
    CHECK(!Result_Ignore(M_Load(&file)));
    M_AddStage(8, 0, 0, 0, 0);
    CHECK(!Result_Ignore(M_Load(&file)));
}

TEST(impossible_packed_and_raw_sizes_fail_before_allocation)
{
    M_Start("BadSizes", 0);
    size_t size;
    uint8_t *data = M_Build(&size);
    memset(data + 0x20, 0xff, 4);
    REPLAY_FILE *file = nullptr;
    CHECK(!Result_Ignore(M_Read(data, size, &file)));
    memset(data + 0x1c, 0xff, 4);
    CHECK(!Result_Ignore(M_Read(data, size, &file)));
    Allocator_Free(&g_HeapAllocator, data, size);
}

TEST(write_rejects_bad_names_metadata_and_body)
{
    M_Start("BadNames", 0);
    REPLAY_FILE *file = nullptr;
    CHECK(Result_Ignore(M_Load(&file)));
    const char *const names[] = { "TooLongName", "😀" };
    for (size_t i = 0; i < ARRAY_SIZE(names); i++) {
        snprintf(file->name, sizeof(file->name), "%s", names[i]);
        uint8_t *data;
        size_t size;
        CHECK(!Result_Ignore(M_Write(file, &data, &size)));
        Allocator_Free(&g_HeapAllocator, data, size);
    }
    strcpy(file->name, "Valid");
    file->character = 2;
    uint8_t *data;
    size_t size;
    CHECK(!Result_Ignore(M_Write(file, &data, &size)));
    Allocator_Free(&g_HeapAllocator, data, size);
    const size_t saved_size = file->body_size;
    file->body_size = 0x6f;
    CHECK(!Result_Ignore(M_Write(file, &data, &size)));
    Allocator_Free(&g_HeapAllocator, data, size);
    file->body_size = saved_size;
    Replay_Free(file);
}

TEST(payload_read_failure_preserves_the_input_handle_and_returns_no_file)
{
    M_Start("ReadFail", 0);
    size_t size;
    uint8_t *const data = M_Build(&size);
    M_FAILING_SOURCE source = { .data = data };
    READER reader;
    Reader_OpenSource(&reader, &m_FailingFuncs, &source, size, "broken replay");
    REPLAY_FILE *file = nullptr;
    CHECK(!Result_Ignore(Replay_Load(&reader, &file)));
    CHECK(file == nullptr);
    CHECK(!source.closed);
    Reader_Close(&reader);
    CHECK(source.closed);
    Allocator_Free(&g_HeapAllocator, data, size);
}

TEST(a_short_decoded_payload_fails_instead_of_filling_missing_bytes)
{
    M_Start("ShortLzs", 0);
    size_t size;
    uint8_t *const data = M_Build(&size);
    data[0x20]++;
    REPLAY_FILE *file = nullptr;
    CHECK(!Result_Ignore(M_Read(data, size, &file)));
    CHECK(file == nullptr);
    Allocator_Free(&g_HeapAllocator, data, size);
}

TEST(retail_embedded_replays_load_and_roundtrip_without_stored_copies)
{
    READER reader;
    CHECK(Result_Log(Th11Data_OpenRetailArchive(&reader), LOG_LEVEL_ERROR));
    ARCHIVE *archive = nullptr;
    CHECK(Result_Log(
        Archive_Open(&g_DataFormat, &reader, &g_HeapAllocator, &archive),
        LOG_LEVEL_ERROR));
    int32_t loaded = 0;
    for (int32_t i = 0; i < Archive_GetCount(archive); i++) {
        const ARCHIVE_ENTRY *const entry = Archive_GetEntry(archive, i);
        const char *const name = ArchiveEntry_GetName(entry);
        const size_t length = strlen(name);
        if (length < 4 || strcmp(name + length - 4, ".rpy") != 0) {
            continue;
        }
        uint8_t *bytes = nullptr;
        CHECK(
            Result_Log(Archive_Read(archive, entry, &bytes), LOG_LEVEL_ERROR));
        REPLAY_FILE *file = nullptr;
        CHECK(Result_Log(
            M_Read(bytes, ArchiveEntry_GetSize(entry), &file),
            LOG_LEVEL_ERROR));
        if (file != nullptr) {
            M_RoundTrip(file);
            Replay_Free(file);
            loaded++;
        }
        Allocator_Free(&g_HeapAllocator, bytes, ArchiveEntry_GetSize(entry));
    }
    Archive_Close(archive);
    CHECK(loaded > 0);
    printf("    loaded and round-tripped %d embedded replays\n", loaded);
}
