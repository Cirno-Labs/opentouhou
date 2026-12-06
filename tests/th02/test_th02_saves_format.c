#include "tests/test.h"
#include "tests/th02/th02_saves.h"
#include "th02/assets/loaders/saves.h"

#include "core/base/memory.h"

#include <string.h>

// Returns the file bytes of five copies of list; the first copy starts
// at byte 0.
static uint8_t *M_Encode(const HIGH_SCORE_LIST *const list, size_t *const size)
{
    HIGH_SCORES high_scores;
    for (size_t i = 0; i < HIGH_SCORE_LIST_COUNT; i++) {
        high_scores.lists[i] = *list;
    }
    return TestSaves_Encode(&high_scores, size);
}

// Reads bytes as the first chunk of an otherwise empty file.
static RESULT M_Read(
    const uint8_t *const bytes, const size_t size, HIGH_SCORE_LIST *const out)
{
    const HIGH_SCORES empty = {};
    size_t file_size;
    uint8_t *const file = TestSaves_Encode(&empty, &file_size);
    CHECK_EQ_INT(size, HIGH_SCORE_CHUNK_SIZE);
    memcpy(file, bytes, size);
    HIGH_SCORES high_scores;
    const RESULT result = TestSaves_Decode(file, file_size, &high_scores);
    Mem_Free(file);
    if (IS_OK(result)) {
        *out = high_scores.lists[0];
    }
    return result;
}

static void M_RepairOuterSum(uint8_t *const bytes)
{
    uint32_t sum = 0;
    for (size_t i = 0; i < HIGH_SCORE_CHUNK_SIZE - 4; i++) {
        sum += (uint8_t)(bytes[i] - 0x12);
    }
    for (size_t i = 0; i < 4; i++) {
        bytes[HIGH_SCORE_CHUNK_SIZE - 4 + i] = sum >> (i * 8);
    }
}

TEST(normal_clears_require_no_continues_and_unlock_extra_after_all_shots)
{
    HIGH_SCORES high_scores;
    TestSaves_Defaults(&high_scores);
    const HIGH_SCORES before = high_scores;
    for (uint8_t shot = 0; shot < 3; shot++) {
        CHECK_EQ_INT(Saves_MarkClear(&high_scores, shot, false, 1), -1);
        CHECK_EQ_INT(
            Saves_MarkClear(&high_scores, shot, false, UINT16_MAX), -1);
    }
    CHECK(memcmp(&high_scores, &before, sizeof(high_scores)) == 0);
    const int16_t markers[] = { 318, 118, 218 };
    for (uint8_t shot = 0; shot < 3; shot++) {
        high_scores.lists[shot].clear_marker = -1;
        CHECK_EQ_INT(Saves_MarkClear(&high_scores, shot, false, 0), shot);
        CHECK_EQ_INT(high_scores.lists[shot].clear_marker, markers[shot]);
        CHECK_EQ_INT(Saves_MarkClear(&high_scores, shot, false, 0), shot);
        CLEARS clears;
        Saves_GetClears(&high_scores, &clears);
        CHECK(clears.game[shot]);
        CHECK(clears.extra_unlocked == (shot == 2));
        CHECK(
            memcmp(
                high_scores.lists[shot].entries, before.lists[shot].entries,
                sizeof(high_scores.lists[shot].entries))
            == 0);
    }
    CHECK(
        memcmp(
            &high_scores.lists[3], &before.lists[3],
            2 * sizeof(HIGH_SCORE_LIST))
        == 0);
}

TEST(extra_clear_keeps_unrelated_bits_and_round_trips_through_score_codec)
{
    HIGH_SCORES high_scores;
    TestSaves_Defaults(&high_scores);
    high_scores.lists[3].clear_marker = (int16_t)0xa5f8;
    const HIGH_SCORES before = high_scores;
    for (uint8_t shot = 0; shot < 3; shot++) {
        CHECK_EQ_INT(Saves_MarkClear(&high_scores, shot, true, UINT16_MAX), 3);
        CHECK_EQ_INT(
            (uint16_t)high_scores.lists[3].clear_marker,
            0xa5f8 | ((1u << (shot + 1)) - 1));
    }
    const HIGH_SCORES completed = high_scores;
    CHECK_EQ_INT(Saves_MarkClear(&high_scores, 2, true, 0), 3);
    CHECK(memcmp(&high_scores, &completed, sizeof(high_scores)) == 0);
    CLEARS clears;
    Saves_GetClears(&high_scores, &clears);
    CHECK(!clears.extra_unlocked);
    for (size_t shot = 0; shot < 3; shot++) {
        CHECK(clears.extra[shot]);
        CHECK(!clears.game[shot]);
    }
    for (size_t difficulty = 0; difficulty < HIGH_SCORE_LIST_COUNT;
         difficulty++) {
        if (difficulty != 3) {
            CHECK(
                memcmp(
                    &high_scores.lists[difficulty], &before.lists[difficulty],
                    sizeof(HIGH_SCORE_LIST))
                == 0);
        }
    }
    size_t size;
    uint8_t *const bytes = M_Encode(&high_scores.lists[3], &size);
    CHECK(bytes != nullptr);
    HIGH_SCORE_LIST decoded;
    CHECK(Result_Ignore(M_Read(bytes, HIGH_SCORE_CHUNK_SIZE, &decoded)));
    CHECK_EQ_INT((uint16_t)decoded.clear_marker, 0xa5ff);
    CHECK(
        memcmp(
            decoded.entries, before.lists[3].entries, sizeof(decoded.entries))
        == 0);
    Mem_Free(bytes);
}

TEST(score_sections_keep_original_arrays_obfuscation_and_wrapped_score_sum)
{
    HIGH_SCORE_LIST list = { .clear_marker = 318 };
    list.entries[0].score = list.entries[1].score = INT32_MAX;
    list.entries[2].score = -1;
    list.entries[0].name_glyphs[0] = 0xfe;
    list.entries[0].name_glyphs[1] = 0xff;
    list.entries[0].stage = 127;
    list.entries[0].year = 2026;
    list.entries[0].day = 21;
    list.entries[0].month = 11;
    list.entries[0].shot_type = 2;
    const HIGH_SCORE_LIST before = list;
    size_t size;
    uint8_t *const bytes = M_Encode(&list, &size);
    CHECK(bytes != nullptr);
    CHECK_EQ_INT(size, HIGH_SCORE_LIST_COUNT * HIGH_SCORE_CHUNK_SIZE);
    CHECK_EQ_INT(bytes[0], 0x50);
    CHECK_EQ_INT(bytes[1], 0x13);
    CHECK_EQ_INT(bytes[42], 0x0f);
    CHECK_EQ_INT(bytes[43], 0x11);
    CHECK_EQ_INT(bytes[116], 0x10);
    CHECK_EQ_INT(bytes[128], (2026 & 255) + 0x12);
    CHECK_EQ_INT(bytes[130], 21 + 0x12);
    CHECK_EQ_INT(bytes[131], 11 + 0x12);
    CHECK_EQ_INT(bytes[168], 2 + 0x12);
    CHECK(memcmp(&list, &before, sizeof(list)) == 0);
    HIGH_SCORE_LIST decoded;
    CHECK(Result_Ignore(M_Read(bytes, HIGH_SCORE_CHUNK_SIZE, &decoded)));
    CHECK_EQ_INT(decoded.clear_marker, 318);
    CHECK_EQ_INT(decoded.entries[0].score, INT32_MAX);
    CHECK_EQ_INT(decoded.entries[2].score, -1);
    CHECK_EQ_INT(decoded.entries[0].name_glyphs[1], 0xff);
    CHECK_EQ_INT(decoded.entries[0].name_glyphs[6], 0);
    CHECK_EQ_INT(decoded.entries[0].year, 2026);
    CHECK_EQ_INT(decoded.entries[0].day, 21);
    CHECK_EQ_INT(decoded.entries[0].month, 11);
    Mem_Free(bytes);
}

TEST(score_integrity_checks_each_inner_sum_even_when_outer_sum_is_valid)
{
    HIGH_SCORE_LIST list = {};
    size_t size;
    uint8_t *const bytes = M_Encode(&list, &size);
    const size_t offsets[] = { 42, 116, 127, 178 };
    for (size_t i = 0; i < ARRAY_SIZE(offsets); i++) {
        uint8_t changed[HIGH_SCORE_CHUNK_SIZE];
        memcpy(changed, bytes, sizeof(changed));
        changed[offsets[i]]++;
        if (i < 3) {
            M_RepairOuterSum(changed);
        }
        HIGH_SCORE_LIST out;
        memset(&out, 0xa5, sizeof(out));
        const HIGH_SCORE_LIST before = out;
        CHECK(!Result_Ignore(M_Read(changed, sizeof(changed), &out)));
        CHECK(memcmp(&out, &before, sizeof(out)) == 0);
    }
    Mem_Free(bytes);
}

TEST(
    score_file_reads_five_sections_ignores_trailing_bytes_and_rejects_truncation)
{
    HIGH_SCORES high_scores = {};
    for (size_t i = 0; i < HIGH_SCORE_LIST_COUNT; i++) {
        high_scores.lists[i].entries[0].score = 1000 + (int32_t)i;
    }
    size_t size;
    uint8_t *const encoded = TestSaves_Encode(&high_scores, &size);
    CHECK_EQ_INT(size, HIGH_SCORE_LIST_COUNT * HIGH_SCORE_CHUNK_SIZE);
    uint8_t *const bytes = Mem_Alloc(size + 1);
    memcpy(bytes, encoded, size);
    bytes[size] = 0x7a;
    HIGH_SCORES out;
    CHECK(Result_Ignore(TestSaves_Decode(bytes, size + 1, &out)));
    CHECK_EQ_INT(out.lists[4].entries[0].score, 1004);
    memset(&out, 0xa5, sizeof(out));
    const HIGH_SCORES before = out;
    CHECK(!Result_Ignore(TestSaves_Decode(bytes, size - 1, &out)));
    CHECK(memcmp(&out, &before, sizeof(out)) == 0);
    Mem_Free(bytes);
    Mem_Free(encoded);
}

TEST(clear_flags_use_shot_specific_difficulty_fields_and_exact_clear_constants)
{
    HIGH_SCORES high_scores = {};
    high_scores.lists[0].clear_marker = 318;
    high_scores.lists[1].clear_marker = 118;
    high_scores.lists[2].clear_marker = 218;
    high_scores.lists[3].clear_marker = -1;
    high_scores.lists[4].clear_marker = 0;
    CLEARS clears;
    Saves_GetClears(&high_scores, &clears);
    CHECK(clears.extra_unlocked);
    CHECK(clears.game[0] && clears.game[1] && clears.game[2]);
    CHECK(clears.extra[0] && clears.extra[1] && clears.extra[2]);
    high_scores.lists[1].clear_marker = 119;
    high_scores.lists[3].clear_marker = 0x102;
    high_scores.lists[4].clear_marker = -1;
    Saves_GetClears(&high_scores, &clears);
    CHECK(!clears.extra_unlocked);
    CHECK(clears.game[0] && !clears.game[1] && clears.game[2]);
    CHECK(!clears.extra[0] && clears.extra[1] && !clears.extra[2]);
}

TEST(factory_scores_reset_all_five_tables_and_emit_identical_valid_sections)
{
    HIGH_SCORES high_scores;
    memset(&high_scores, 0xa5, sizeof(high_scores));
    TestSaves_Defaults(&high_scores);
    CHECK_EQ_INT(high_scores.lists[0].entries[0].score, 10000);
    CHECK_EQ_INT(high_scores.lists[4].entries[9].score, 1000);
    CHECK_EQ_INT(high_scores.lists[4].entries[9].stage, 1);
    CHECK_EQ_INT(high_scores.lists[0].entries[0].year, 1900);
    const uint8_t name[] = { 0xda, 0xda, 0xda, 0xda, 0xda, 0xda, 0 };
    CHECK(
        memcmp(high_scores.lists[0].entries[0].name_glyphs, name, sizeof(name))
        == 0);
    CLEARS clears;
    Saves_GetClears(&high_scores, &clears);
    CHECK(!clears.extra_unlocked);
    for (size_t shot = 0; shot < 3; shot++) {
        CHECK(!clears.game[shot] && !clears.extra[shot]);
    }
    size_t size;
    uint8_t *const bytes = TestSaves_Encode(&high_scores, &size);
    CHECK_EQ_INT(size, HIGH_SCORE_LIST_COUNT * HIGH_SCORE_CHUNK_SIZE);
    for (size_t difficulty = 1; difficulty < HIGH_SCORE_LIST_COUNT;
         difficulty++) {
        CHECK(
            memcmp(
                bytes, bytes + difficulty * HIGH_SCORE_CHUNK_SIZE,
                HIGH_SCORE_CHUNK_SIZE)
            == 0);
    }
    HIGH_SCORES loaded;
    CHECK(Result_Ignore(TestSaves_Decode(bytes, size, &loaded)));
    CHECK_EQ_INT(loaded.lists[4].entries[9].score, 1000);
    CHECK_EQ_INT(loaded.lists[4].entries[9].stage, 1);
    Mem_Free(bytes);
}
