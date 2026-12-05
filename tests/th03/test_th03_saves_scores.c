#include "tests/test.h"
#include "tests/test_dir.h"
#include "th03/assets/loaders/saves.h"

#include "core/io/file.h"

#include <string.h>

#define SECTION_SIZE 206
#define FILE_SIZE (4 * SECTION_SIZE)

typedef struct {
    VFS *original;
    VFS *user;
    char *original_dir;
    char *user_dir;
} FIXTURE;

static FIXTURE M_Open(const bool writable)
{
    FIXTURE fixture = {
        .original = Vfs_Create(&g_HeapAllocator),
        .user = Vfs_Create(&g_HeapAllocator),
        .original_dir = TestDir_Prepare("original"),
        .user_dir = TestDir_Prepare("user"),
    };
    CHECK(Result_Ignore(
        Vfs_MountDir(fixture.original, "", fixture.original_dir, 0, false)));
    CHECK(Result_Ignore(
        Vfs_MountDir(fixture.user, "", fixture.user_dir, 0, writable)));
    return fixture;
}

static void M_Close(FIXTURE *const fixture)
{
    Vfs_Destroy(fixture->user);
    Vfs_Destroy(fixture->original);
    Mem_Free(fixture->user_dir);
    Mem_Free(fixture->original_dir);
}

static void M_Write(
    const char *directory, const char *name, const void *bytes, size_t size)
{
    char *const path = TestDir_Join(directory, name);
    TestDir_Write(path, bytes, size);
    Mem_Free(path);
}

static void M_CheckFile(
    const char *directory, const uint8_t *bytes, size_t size)
{
    char *const path = TestDir_Join(directory, "YUME.NEM");
    READER reader;
    CHECK(Result_Ignore(Reader_OpenFile(&reader, path)));
    CHECK_EQ_INT(Reader_Size(&reader), size);
    uint8_t actual[FILE_SIZE];
    CHECK(size <= sizeof(actual));
    Reader_ReadBytes(&reader, actual, size);
    CHECK(Result_Ignore(Reader_Result(&reader)));
    CHECK(memcmp(actual, bytes, size) == 0);
    Reader_Close(&reader);
    Mem_Free(path);
}

static void M_Encrypt(uint8_t bytes[SECTION_SIZE])
{
    uint16_t sum = 0;
    for (size_t i = 2; i < SECTION_SIZE; i++) {
        sum = (uint16_t)(sum + bytes[i]);
    }
    bytes[0] = (uint8_t)sum;
    bytes[1] = (uint8_t)(sum >> 8);
    bytes[203] = (uint8_t)(bytes[203] - bytes[204] - bytes[205]);
    for (int32_t i = 202; i >= 0; i--) {
        const uint8_t next = bytes[i + 1];
        const uint8_t rotate = (uint8_t)((next >> 3) | (next << 5));
        bytes[i] = (uint8_t)(bytes[i] - bytes[204] - (rotate ^ bytes[205]));
    }
}

static void M_Plain(uint8_t bytes[SECTION_SIZE], size_t rank)
{
    memset(bytes, 0, SECTION_SIZE);
    const uint8_t name[] = { 45, 44, 41, 32, 28, 16, 12, 0 };
    const uint8_t score[] = { 35, 40, 39, 38, 37, 36, 35, 34, 33, 36 };
    for (size_t place = 0; place < 10; place++) {
        memcpy(bytes + 2 + place * 8, name, sizeof(name));
        memcpy(bytes + 84 + place * 10, score, sizeof(score));
        bytes[184 + place] = (uint8_t)((place + rank) % 10);
        bytes[194 + place] = (uint8_t)(32 + place);
    }
    bytes[194] = 48;
    bytes[82] = rank == 2 ? 99 : 18;
    bytes[83] = (uint8_t)(137 + rank);
    bytes[204] = (uint8_t)(231 - rank);
    bytes[205] = (uint8_t)(73 + rank);
}

static void M_Bytes(uint8_t bytes[FILE_SIZE])
{
    for (size_t rank = 0; rank < 4; rank++) {
        M_Plain(bytes + rank * SECTION_SIZE, rank);
        M_Encrypt(bytes + rank * SECTION_SIZE);
    }
}

static void M_Original(FIXTURE *fixture, const uint8_t *bytes, size_t size)
{
    M_Write(fixture->original_dir, "YUME.NEM", bytes, size);
    Vfs_Destroy(fixture->original);
    fixture->original = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(
        Vfs_MountDir(fixture->original, "", fixture->original_dir, 0, false)));
}

TEST(factory_tables_are_created_only_in_the_user_directory)
{
    FIXTURE fixture = M_Open(true);
    HIGH_SCORES scores;
    CHECK(Result_Ignore(
        Saves_LoadScores(fixture.original, fixture.user, &scores)));
    CHECK(!Saves_CharactersUnlocked(&scores));
    CHECK(!Vfs_Exists(fixture.original, "YUME.NEM"));
    for (size_t rank = 0; rank < 4; rank++) {
        CHECK_EQ_INT(scores.sections[rank].cleared, 18);
        for (size_t place = 0; place < 10; place++) {
            const HIGH_SCORE_RECORD *const record =
                &scores.sections[rank].records[place];
            CHECK_EQ_STR(record->name, "........");
            CHECK_EQ_INT(record->score, 1000 - place * 100);
            CHECK_EQ_INT(record->continues, 0);
            CHECK_EQ_INT(record->leading_digit, 0);
            CHECK_EQ_INT(record->character, 0);
            CHECK_EQ_INT(record->stage, 1);
        }
    }
    M_Close(&fixture);
}

TEST(import_decodes_readable_names_and_preserves_original_bytes_exactly)
{
    FIXTURE fixture = M_Open(true);
    uint8_t bytes[FILE_SIZE];
    M_Bytes(bytes);
    M_Original(&fixture, bytes, sizeof(bytes));
    HIGH_SCORES scores;
    CHECK(Result_Ignore(
        Saves_LoadScores(fixture.original, fixture.user, &scores)));
    CHECK(Saves_CharactersUnlocked(&scores));
    for (size_t rank = 0; rank < 4; rank++) {
        const HIGH_SCORE_SECTION *const section = &scores.sections[rank];
        CHECK_EQ_INT(section->reserved, 137 + rank);
        CHECK_EQ_INT(section->keys[0], 231 - rank);
        CHECK_EQ_INT(section->keys[1], 73 + rank);
        for (size_t place = 0; place < 10; place++) {
            const HIGH_SCORE_RECORD *const record = &section->records[place];
            CHECK_EQ_STR(record->name, "AMNZ09!?");
            CHECK_EQ_INT(record->score, 12345678);
            CHECK_EQ_INT(record->continues, 3);
            CHECK_EQ_INT(record->leading_digit, 4);
            CHECK_EQ_INT(record->character, (place + rank) % 10);
            CHECK_EQ_INT(record->stage, place == 0 ? 99 : place);
        }
    }
    M_CheckFile(fixture.original_dir, bytes, sizeof(bytes));
    M_CheckFile(fixture.user_dir, bytes, sizeof(bytes));
    M_Close(&fixture);
}

TEST(user_edits_persist_across_restart_and_take_precedence)
{
    FIXTURE fixture = M_Open(true);
    uint8_t bytes[FILE_SIZE];
    M_Bytes(bytes);
    M_Original(&fixture, bytes, sizeof(bytes));
    HIGH_SCORES scores;
    CHECK(Result_Ignore(
        Saves_LoadScores(fixture.original, fixture.user, &scores)));
    memcpy(scores.sections[3].records[0].name, "REIMU   ", 9);
    scores.sections[3].records[0].score = 99999999;
    scores.sections[3].records[0].continues = 0;
    scores.sections[3].records[0].stage = 99;
    scores.sections[3].cleared = 99;
    CHECK(Result_Ignore(Saves_SaveScores(fixture.user, &scores)));
    Vfs_Destroy(fixture.user);
    fixture.user = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(
        Vfs_MountDir(fixture.user, "", fixture.user_dir, 0, false)));
    HIGH_SCORES loaded;
    CHECK(Result_Ignore(
        Saves_LoadScores(fixture.original, fixture.user, &loaded)));
    CHECK(memcmp(&loaded, &scores, sizeof(scores)) == 0);
    M_CheckFile(fixture.original_dir, bytes, sizeof(bytes));
    M_Close(&fixture);
}

TEST(native_config_prevents_import_after_user_scores_are_removed)
{
    FIXTURE fixture = M_Open(true);
    uint8_t bytes[FILE_SIZE];
    M_Bytes(bytes);
    M_Original(&fixture, bytes, sizeof(bytes));
    CHECK(Result_Ignore(Vfs_Write(fixture.user, "CONFIG.INI", "", 0)));
    HIGH_SCORES scores;
    CHECK(Result_Ignore(
        Saves_LoadScores(fixture.original, fixture.user, &scores)));
    CHECK(!Saves_CharactersUnlocked(&scores));
    CHECK_EQ_STR(scores.sections[0].records[0].name, "........");
    M_CheckFile(fixture.original_dir, bytes, sizeof(bytes));
    M_Close(&fixture);
}

TEST(corrupt_user_data_is_not_removed_or_replaced_and_output_is_unchanged)
{
    FIXTURE fixture = M_Open(true);
    uint8_t bytes[FILE_SIZE];
    M_Bytes(bytes);
    bytes[3 * SECTION_SIZE] ^= 1;
    M_Write(fixture.user_dir, "YUME.NEM", bytes, sizeof(bytes));
    HIGH_SCORES scores;
    memset(&scores, 0xa5, sizeof(scores));
    const HIGH_SCORES before = scores;
    CHECK(!Result_Ignore(
        Saves_LoadScores(fixture.original, fixture.user, &scores)));
    CHECK(memcmp(&scores, &before, sizeof(scores)) == 0);
    M_CheckFile(fixture.user_dir, bytes, sizeof(bytes));
    M_Write(fixture.user_dir, "YUME.NEM", bytes, sizeof(bytes) - 1);
    CHECK(!Result_Ignore(
        Saves_LoadScores(fixture.original, fixture.user, &scores)));
    CHECK(memcmp(&scores, &before, sizeof(scores)) == 0);
    M_CheckFile(fixture.user_dir, bytes, sizeof(bytes) - 1);
    M_Close(&fixture);
}

TEST(checksummed_invalid_fields_fail_before_import_writes)
{
    FIXTURE fixture = M_Open(true);
    const size_t offsets[] = { 2, 84, 85, 93, 184, 194, 194 };
    const uint8_t invalid[] = { 13, 31, 42, 255, 10, 47, 131 };
    for (size_t test = 0; test < ARRAY_SIZE(offsets); test++) {
        uint8_t bytes[FILE_SIZE];
        M_Bytes(bytes);
        M_Plain(bytes, 0);
        bytes[offsets[test]] = invalid[test];
        M_Encrypt(bytes);
        M_Original(&fixture, bytes, sizeof(bytes));
        HIGH_SCORES scores = {};
        const HIGH_SCORES before = scores;
        CHECK(!Result_Ignore(
            Saves_LoadScores(fixture.original, fixture.user, &scores)));
        CHECK(memcmp(&scores, &before, sizeof(scores)) == 0);
        CHECK(!Vfs_Exists(fixture.user, "YUME.NEM"));
        M_CheckFile(fixture.original_dir, bytes, sizeof(bytes));
    }
    M_Close(&fixture);
}

TEST(read_only_user_storage_can_load_existing_data_but_cannot_create_or_replace)
{
    FIXTURE fixture = M_Open(false);
    HIGH_SCORES scores = {};
    const HIGH_SCORES before = scores;
    CHECK(!Result_Ignore(
        Saves_LoadScores(fixture.original, fixture.user, &scores)));
    CHECK(memcmp(&scores, &before, sizeof(scores)) == 0);
    uint8_t bytes[FILE_SIZE];
    M_Bytes(bytes);
    M_Write(fixture.user_dir, "YUME.NEM", bytes, sizeof(bytes));
    Vfs_Destroy(fixture.user);
    fixture.user = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(
        Vfs_MountDir(fixture.user, "", fixture.user_dir, 0, false)));
    CHECK(Result_Ignore(
        Saves_LoadScores(fixture.original, fixture.user, &scores)));
    scores.sections[0].records[0].score = 1;
    CHECK(!Result_Ignore(Saves_SaveScores(fixture.user, &scores)));
    M_CheckFile(fixture.user_dir, bytes, sizeof(bytes));
    M_Close(&fixture);
}

TEST(invalid_native_edits_do_not_replace_the_valid_user_file)
{
    FIXTURE fixture = M_Open(true);
    HIGH_SCORES scores;
    CHECK(Result_Ignore(
        Saves_LoadScores(fixture.original, fixture.user, &scores)));
    char *const path = TestDir_Join(fixture.user_dir, "YUME.NEM");
    char *const before = TestDir_Read(path);
    scores.sections[0].records[0].name[0] = 'a';
    CHECK(!Result_Ignore(Saves_SaveScores(fixture.user, &scores)));
    M_CheckFile(fixture.user_dir, (const uint8_t *)before, FILE_SIZE);
    Mem_Free(before);
    Mem_Free(path);
    M_Close(&fixture);
}

TEST(failed_temporary_file_creation_keeps_the_previous_scores)
{
    FIXTURE fixture = M_Open(true);
    HIGH_SCORES scores;
    CHECK(Result_Ignore(
        Saves_LoadScores(fixture.original, fixture.user, &scores)));
    char *const path = TestDir_Join(fixture.user_dir, "YUME.NEM");
    char *const before = TestDir_Read(path);
    char *const temporary = TestDir_Join(fixture.user_dir, "YUME.NEM.tmp");
    CHECK(Result_Ignore(File_MakeDir(temporary)));
    scores.sections[0].records[0].score = 12345;
    CHECK(!Result_Ignore(Saves_SaveScores(fixture.user, &scores)));
    M_CheckFile(fixture.user_dir, (const uint8_t *)before, FILE_SIZE);
    Mem_Free(before);
    Mem_Free(temporary);
    Mem_Free(path);
    M_Close(&fixture);
}

TEST(preparing_a_rank_draws_three_keys_and_marks_only_an_uncontinued_clear)
{
    FIXTURE fixture = M_Open(true);
    HIGH_SCORES scores;
    CHECK(Result_Ignore(
        Saves_LoadScores(fixture.original, fixture.user, &scores)));
    for (uint8_t credits = 0; credits <= 3; credits++) {
        HIGH_SCORE_SECTION *const section = &scores.sections[credits];
        uint32_t seed = 0x12345678;
        Saves_PrepareSection(section, &seed, 99, credits);
        CHECK_EQ_INT(seed, 0x3f10cd47);
        CHECK_EQ_INT(section->keys[0], 0x5e);
        CHECK_EQ_INT(section->keys[1], 0x0e);
        CHECK_EQ_INT(section->reserved, 0x10);
        CHECK_EQ_INT(section->cleared, credits == 3 ? 99 : 18);
    }
    CHECK(Result_Ignore(Saves_SaveScores(fixture.user, &scores)));
    HIGH_SCORES loaded;
    CHECK(Result_Ignore(
        Saves_LoadScores(fixture.original, fixture.user, &loaded)));
    CHECK(Saves_CharactersUnlocked(&loaded));
    for (uint8_t rank = 0; rank < 4; rank++) {
        CHECK_EQ_INT(loaded.sections[rank].cleared, rank == 3 ? 99 : 18);
    }
    uint32_t seed = 1;
    Saves_PrepareSection(&loaded.sections[0], &seed, 8, 3);
    CHECK_EQ_INT(loaded.sections[0].cleared, 18);
    Saves_PrepareSection(&loaded.sections[3], &seed, 4, 0);
    CHECK_EQ_INT(loaded.sections[3].cleared, 99);
    M_Close(&fixture);
}
