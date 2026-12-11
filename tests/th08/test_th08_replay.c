#include "tests/test.h"
#include "th08/replay.h"
#include "th08/session.h"

#include "core/base/memory.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <string.h>

static const uint8_t m_Random[3] = { 0x5a, 0x11, 0xc3 };

static uint32_t M_U32(const uint8_t *const bytes, const size_t offset)
{
    return (uint32_t)bytes[offset] | (uint32_t)bytes[offset + 1] << 8
        | (uint32_t)bytes[offset + 2] << 16 | (uint32_t)bytes[offset + 3] << 24;
}

static REPLAY_STAGE *M_Stage(const int32_t score, const int32_t frame_count)
{
    REPLAY_STAGE *const stage = Mem_AllocZ(sizeof(REPLAY_STAGE));
    stage->score = score;
    stage->point_items_total = 120;
    stage->graze_total = 345;
    stage->point_extends = 2;
    stage->next_extend_points = 500;
    stage->max_point_value = 104560;
    stage->gauge = -1234;
    stage->rng_seed = 0xbeef;
    stage->power = 128;
    stage->lives = 3;
    stage->bombs = 2;
    stage->rank = 9;
    stage->power_item_combo = 4;
    stage->spell_cards = 5;
    stage->clock = 3;
    stage->unknown = 0x77;
    stage->frame_count = frame_count;
    stage->frames = Mem_AllocArr((size_t)frame_count, sizeof(stage->frames[0]));
    for (int32_t i = 0; i < frame_count; i++) {
        stage->frames[i].buttons = (uint16_t)(i * 37 % 256);
    }
    return stage;
}

// Builds a replay of stages 3 and 4B, with every header field set.
static REPLAY_FILE *M_File(void)
{
    REPLAY_FILE *const file = Mem_AllocZ(sizeof(REPLAY_FILE));
    file->saved = 1;
    file->shot = SHOT_TYPE_GHOST_TEAM;
    file->difficulty = DIFFICULTY_LUNATIC;
    memcpy(file->date, "12/11", 6);
    strcpy(file->name, "霊夢");
    file->in_practice = true;
    file->spell_card = -1;
    file->score = 123456789;
    file->slowdown = 0.25f;
    file->slowdown_plus = 1.37f;
    file->version_byte = 100;
    file->sub_version = 0x100;
    file->format_version = 30;
    memcpy(file->random, m_Random, sizeof(file->random));
    file->clear_level = 2;
    file->config[0] = 0x42;
    file->exe_size = 0x12345;
    file->exe_checksum = 0xdeadbeef;
    memcpy(file->exe_version, "0100d", 6);
    file->unknown.after_flags[1] = 0x81;
    file->unknown.after_key[0] = 0x82;
    file->unknown.after_config[0x23] = 0x83;
    file->unknown.after_clear_level[2] = 0x84;
    file->unknown.after_exe_version[1] = 0x85;
    const int32_t slots[] = { STAGE_3, STAGE_4B };
    for (size_t i = 0; i < 2; i++) {
        const int32_t slot = slots[i];
        file->stages[slot] = M_Stage(1000 * (int32_t)(i + 1), 50 + (int32_t)i);
        file->fps_counts[slot] = 3;
        file->fps[slot] = Mem_AllocZ(3);
        file->fps[slot][0] = (uint8_t)(0x80 | (60 - i));
        file->fps[slot][1] = 59;
        file->fps[slot][2] = 60;
    }
    file->user_size = 6;
    file->user = Mem_Alloc(6);
    memcpy(file->user, "USER\0\0", 6);
    return file;
}

static uint8_t *M_Encode(const REPLAY_FILE *const file, size_t *const size)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(IS_OK(Replay_Write(&writer, file)));
    uint8_t *const bytes = Writer_TakeBuffer(&writer, size);
    Result_Ignore(Writer_Close(&writer));
    return bytes;
}

static REPLAY_FILE *M_Decode(const uint8_t *const bytes, const size_t size)
{
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size, "test.rpy");
    REPLAY_FILE *file = nullptr;
    const RESULT result = Replay_Load(&reader, &file);
    Reader_Close(&reader);
    if (!IS_OK(result)) {
        Result_Ignore(result);
        return nullptr;
    }
    return file;
}

TEST(write_then_read_round_trips_every_field)
{
    REPLAY_FILE *const file = M_File();
    size_t size = 0;
    uint8_t *const bytes = M_Encode(file, &size);
    REPLAY_FILE *const read = M_Decode(bytes, size);
    CHECK(read != nullptr);
    CHECK_EQ_INT(read->saved, 1);
    CHECK_EQ_INT(read->shot, SHOT_TYPE_GHOST_TEAM);
    CHECK_EQ_INT(read->difficulty, DIFFICULTY_LUNATIC);
    CHECK_EQ_STR(read->date, "12/11");
    CHECK_EQ_STR(read->name, "霊夢");
    CHECK(read->in_practice);
    CHECK_EQ_INT(read->spell_card, -1);
    CHECK_EQ_INT(read->score, 123456789);
    CHECK(read->slowdown == 0.25f);
    CHECK(read->slowdown_plus == 1.37f);
    CHECK_EQ_INT(read->version_byte, 100);
    CHECK_EQ_INT(read->sub_version, 0x100);
    CHECK_EQ_INT(read->format_version, 30);
    CHECK_EQ_INT(read->clear_level, 2);
    CHECK_EQ_INT(read->config[0], 0x42);
    CHECK_EQ_INT(read->exe_size, 0x12345);
    CHECK_EQ_INT(read->exe_checksum, 0xdeadbeef);
    CHECK_EQ_STR(read->exe_version, "0100d");
    CHECK(memcmp(read->random, m_Random, 3) == 0);
    CHECK(memcmp(&read->unknown, &file->unknown, sizeof(file->unknown)) == 0);
    CHECK_EQ_INT(read->user_size, 6);
    CHECK(memcmp(read->user, "USER\0\0", 6) == 0);
    for (int32_t slot = 0; slot < STAGE_COUNT; slot++) {
        CHECK(
            (read->stages[slot] != nullptr) == (file->stages[slot] != nullptr));
        if (file->stages[slot] == nullptr) {
            continue;
        }
        const REPLAY_STAGE *const a = file->stages[slot];
        const REPLAY_STAGE *const b = read->stages[slot];
        CHECK_EQ_INT(b->score, a->score);
        CHECK_EQ_INT(b->point_items_total, 120);
        CHECK_EQ_INT(b->graze_total, 345);
        CHECK_EQ_INT(b->point_extends, 2);
        CHECK_EQ_INT(b->next_extend_points, 500);
        CHECK_EQ_INT(b->max_point_value, 104560);
        CHECK_EQ_INT(b->gauge, -1234);
        CHECK_EQ_INT(b->rng_seed, 0xbeef);
        CHECK_EQ_INT(b->power, 128);
        CHECK_EQ_INT(b->lives, 3);
        CHECK_EQ_INT(b->bombs, 2);
        CHECK_EQ_INT(b->rank, 9);
        CHECK_EQ_INT(b->power_item_combo, 4);
        CHECK_EQ_INT(b->spell_cards, 5);
        CHECK_EQ_INT(b->clock, 3);
        CHECK_EQ_INT(b->unknown, 0x77);
        CHECK_EQ_INT(b->frame_count, a->frame_count);
        for (int32_t i = 0; i < a->frame_count; i++) {
            CHECK_EQ_INT(b->frames[i].buttons, a->frames[i].buttons);
        }
        CHECK_EQ_INT(read->fps_counts[slot], 3);
        CHECK(memcmp(read->fps[slot], file->fps[slot], 3) == 0);
    }
    size_t again_size = 0;
    uint8_t *const again = M_Encode(read, &again_size);
    CHECK_EQ_INT(again_size, size);
    CHECK(memcmp(again, bytes, size) == 0);
    Mem_Free(again);
    Replay_Free(read);
    Mem_Free(bytes);
    Replay_Free(file);
}

TEST(cipher_starts_at_0x18_and_checksum_at_the_key)
{
    REPLAY_FILE *const file = M_File();
    size_t size = 0;
    uint8_t *const bytes = M_Encode(file, &size);
    CHECK(memcmp(bytes, "T8RP\x06\x00\x00\x01", 8) == 0);
    CHECK_EQ_INT(bytes[0x14], m_Random[2]);
    CHECK_EQ_INT(bytes[0x15], m_Random[0]);
    const uint32_t body_size = M_U32(bytes, 0xc);
    CHECK_EQ_INT(body_size, size - 6);
    CHECK(memcmp(bytes + body_size, "USER", 4) == 0);
    uint8_t key = m_Random[0];
    for (size_t i = 0x18; i < body_size; i++) {
        bytes[i] = (uint8_t)(bytes[i] - key);
        key = (uint8_t)(key + 7);
    }
    CHECK_EQ_INT(M_U32(bytes, 0x18), body_size - 0x68);
    uint32_t checksum = 0x3f000318u;
    for (size_t i = 0x15; i < body_size; i++) {
        checksum += bytes[i];
    }
    CHECK_EQ_INT(checksum, M_U32(bytes, 0x10));
    // Stages 3 and 4B sit after the 0x134-byte header, in slot order.
    CHECK_EQ_INT(M_U32(bytes, 0x20 + 4 * STAGE_3), 0x134);
    CHECK_EQ_INT(M_U32(bytes, 0x20 + 4 * STAGE_4B), 0x134 + 0x24 + 50 * 2);
    CHECK_EQ_INT(M_U32(bytes, 0x20 + 4 * STAGE_4A), 0);
    Mem_Free(bytes);
    Replay_Free(file);
}

TEST(a_short_name_keeps_the_rest_of_no_name)
{
    REPLAY_FILE *const file = M_File();
    strcpy(file->name, "AB");
    size_t size = 0;
    uint8_t *const bytes = M_Encode(file, &size);
    REPLAY_FILE *const read = M_Decode(bytes, size);
    CHECK(read != nullptr);
    CHECK_EQ_STR(read->name, "AB");
    Replay_Free(read);
    Mem_Free(bytes);
    strcpy(file->name, "ABCDEFGHI");
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    const RESULT result = Replay_Write(&writer, file);
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    Result_Ignore(Writer_Close(&writer));
    Replay_Free(file);
}

TEST(rejects_corrupt_files)
{
    REPLAY_FILE *const file = M_File();
    size_t size = 0;
    uint8_t *const bytes = M_Encode(file, &size);
    const size_t offsets[] = { 0, 4, 6, 0x20, 0x80, size - 7 };
    for (size_t i = 0; i < sizeof(offsets) / sizeof(offsets[0]); i++) {
        bytes[offsets[i]] ^= 1;
        CHECK(M_Decode(bytes, size) == nullptr);
        bytes[offsets[i]] ^= 1;
    }
    CHECK(M_Decode(bytes, 0x60) == nullptr);
    CHECK(M_Decode(bytes, size - 7) == nullptr);
    REPLAY_FILE *const read = M_Decode(bytes, size);
    CHECK(read != nullptr);
    Replay_Free(read);
    Mem_Free(bytes);
    file->config[0x25] = 1;
    uint8_t *const disabled = M_Encode(file, &size);
    CHECK(M_Decode(disabled, size) == nullptr);
    Mem_Free(disabled);
    Replay_Free(file);
}

// Decrypts the body of an encoded replay in place.
static void M_Unseal(uint8_t *const bytes)
{
    const uint32_t body_size = M_U32(bytes, 0xc);
    uint8_t key = bytes[0x15];
    for (size_t i = 0x18; i < body_size; i++) {
        bytes[i] = (uint8_t)(bytes[i] - key);
        key = (uint8_t)(key + 7);
    }
}

static void M_PutU32(
    uint8_t *const bytes, const size_t offset, const uint32_t value)
{
    for (size_t i = 0; i < 4; i++) {
        bytes[offset + i] = (uint8_t)(value >> (i * 8));
    }
}

// Stores the checksum of a decrypted body and encrypts it again.
static void M_Seal(uint8_t *const bytes)
{
    const uint32_t body_size = M_U32(bytes, 0xc);
    uint32_t checksum = 0x3f000318u;
    for (size_t i = 0x15; i < body_size; i++) {
        checksum += bytes[i];
    }
    M_PutU32(bytes, 0x10, checksum);
    uint8_t key = bytes[0x15];
    for (size_t i = 0x18; i < body_size; i++) {
        bytes[i] = (uint8_t)(bytes[i] + key);
        key = (uint8_t)(key + 7);
    }
}

// Returns a decrypted copy of bytes.
static uint8_t *M_Copy(const uint8_t *const bytes, const size_t size)
{
    uint8_t *const copy = Mem_Alloc(size);
    memcpy(copy, bytes, size);
    M_Unseal(copy);
    return copy;
}

// Builds a replay of empty frames and frame rates, which LZSS packs with
// matches.
static REPLAY_FILE *M_PackedFile(void)
{
    REPLAY_FILE *const file = M_File();
    for (int32_t slot = 0; slot < STAGE_COUNT; slot++) {
        if (file->stages[slot] == nullptr) {
            continue;
        }
        memset(
            file->stages[slot]->frames, 0,
            (size_t)file->stages[slot]->frame_count * sizeof(REPLAY_FRAME));
        Mem_Free(file->fps[slot]);
        file->fps_counts[slot] = 64;
        file->fps[slot] = Mem_AllocZ(64);
    }
    return file;
}

TEST(reads_data_packed_with_matches)
{
    REPLAY_FILE *const file = M_PackedFile();
    size_t size = 0;
    uint8_t *const bytes = M_Encode(file, &size);
    uint8_t *const plain = M_Copy(bytes, size);
    CHECK(M_U32(plain, 0x18) * 2 < M_U32(plain, 0x1c));
    REPLAY_FILE *const read = M_Decode(bytes, size);
    CHECK(read != nullptr);
    CHECK_EQ_INT(read->stages[STAGE_4B]->frame_count, 51);
    CHECK_EQ_INT(read->fps_counts[STAGE_4B], 64);
    Replay_Free(read);
    Mem_Free(plain);
    Mem_Free(bytes);
    Replay_Free(file);
}

TEST(rejects_lzss_streams_that_end_early_or_overrun)
{
    REPLAY_FILE *const file = M_PackedFile();
    size_t size = 0;
    uint8_t *const bytes = M_Encode(file, &size);
    const uint32_t body_size = M_U32(bytes, 0xc);

    uint8_t *const early = M_Copy(bytes, size);
    M_PutU32(early, 0xc, body_size - 4);
    M_PutU32(early, 0x18, body_size - 4 - 0x68);
    M_Seal(early);
    CHECK(M_Decode(early, body_size - 4) == nullptr);
    Mem_Free(early);

    uint8_t *const overrun = M_Copy(bytes, size);
    M_PutU32(overrun, 0x1c, M_U32(overrun, 0x1c) - 1);
    M_Seal(overrun);
    CHECK(M_Decode(overrun, size) == nullptr);
    Mem_Free(overrun);

    Mem_Free(bytes);
    Replay_Free(file);
}

TEST(rejects_bad_slot_offsets_and_stage_sizes)
{
    REPLAY_FILE *const file = M_File();
    size_t size = 0;
    uint8_t *const bytes = M_Encode(file, &size);
    uint8_t *const plain = M_Copy(bytes, size);
    const size_t stage_3 = 0x20 + 4 * STAGE_3;
    const size_t stage_4b = 0x20 + 4 * STAGE_4B;
    const uint32_t image_size = M_U32(plain, 0x1c) + 0x68;
    const struct {
        size_t field;
        uint32_t value;
    } cases[] = {
        { stage_3, 0x100 }, // inside the header
        { stage_3, image_size }, // past the data
        { stage_4b, M_U32(plain, stage_4b) + 1 }, // stage 3 ends mid-frame
        { stage_4b, M_U32(plain, stage_3) + 0x10 }, // stage 3 is too short
        { 0x20 + 4 * STAGE_6A, 0x200 }, // a stage without frame rates
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        uint8_t *const bad = M_Copy(bytes, size);
        M_PutU32(bad, cases[i].field, cases[i].value);
        M_Seal(bad);
        CHECK(M_Decode(bad, size) == nullptr);
        Mem_Free(bad);
    }
    Mem_Free(plain);
    Mem_Free(bytes);
    Replay_Free(file);
}

// Returns whether the file, once written, reads back.
static bool M_ReadsBack(const REPLAY_FILE *const file)
{
    size_t size = 0;
    uint8_t *const bytes = M_Encode(file, &size);
    REPLAY_FILE *const read = M_Decode(bytes, size);
    const bool ok = read != nullptr;
    Replay_Free(read);
    Mem_Free(bytes);
    return ok;
}

TEST(rejects_bad_shots_difficulties_and_dates)
{
    REPLAY_FILE *const file = M_File();
    file->shot = SHOT_TYPE_YUYUKO;
    file->difficulty = DIFFICULTY_PHANTASM;
    CHECK(M_ReadsBack(file));
    file->shot = SHOT_TYPE_COUNT;
    CHECK(!M_ReadsBack(file));
    file->shot = SHOT_TYPE_YUYUKO;
    file->difficulty = DIFFICULTY_COUNT;
    CHECK(!M_ReadsBack(file));
    file->difficulty = DIFFICULTY_NORMAL;
    file->date[0] = (char)0x81;
    CHECK(!M_ReadsBack(file));
    Replay_Free(file);
}

TEST(keeps_a_mismatching_executable_identity)
{
    REPLAY_FILE *const file = M_File();
    file->exe_size = 1;
    file->exe_checksum = 2;
    memcpy(file->exe_version, "9999z", 6);
    size_t size = 0;
    uint8_t *const bytes = M_Encode(file, &size);
    REPLAY_FILE *const read = M_Decode(bytes, size);
    CHECK(read != nullptr);
    CHECK_EQ_INT(read->exe_size, 1);
    CHECK_EQ_INT(read->exe_checksum, 2);
    CHECK_EQ_STR(read->exe_version, "9999z");
    Replay_Free(read);
    Mem_Free(bytes);
    Replay_Free(file);
}

TEST(decodes_eight_byte_cp932_names)
{
    REPLAY_FILE *const file = M_File();
    strcpy(file->name, "ｱｲｳｴｵｶｷｸ");
    size_t size = 0;
    uint8_t *const bytes = M_Encode(file, &size);
    REPLAY_FILE *const read = M_Decode(bytes, size);
    CHECK(read != nullptr);
    CHECK_EQ_STR(read->name, "ｱｲｳｴｵｶｷｸ");
    Replay_Free(read);
    Mem_Free(bytes);
    strcpy(file->name, "東方永夜");
    CHECK(M_ReadsBack(file));
    strcpy(file->name, "東方永夜抄");
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    const RESULT result = Replay_Write(&writer, file);
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    Result_Ignore(Writer_Close(&writer));
    Replay_Free(file);
}

TEST(summary_holds_what_the_replay_menu_shows)
{
    REPLAY_FILE *const file = M_File();
    file->spell_card = 141;
    REPLAY_SUMMARY summary;
    Replay_Summarize(file, &summary);
    CHECK_EQ_INT(summary.shot, SHOT_TYPE_GHOST_TEAM);
    CHECK_EQ_INT(summary.spell_card, 141);
    CHECK_EQ_STR(summary.name, "霊夢");
    CHECK(summary.stages[STAGE_3]);
    CHECK(!summary.stages[STAGE_4A]);
    CHECK_EQ_INT(summary.stage_scores[STAGE_4B], 2000);
    Replay_Free(file);
}
