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

static void M_Plain(uint8_t bytes[SECTION_SIZE], size_t difficulty)
{
    memset(bytes, 0, SECTION_SIZE);
    const uint8_t name[] = { 45, 44, 41, 32, 28, 16, 12, 0 };
    const uint8_t score[] = { 35, 40, 39, 38, 37, 36, 35, 34, 33, 36 };
    for (size_t place = 0; place < 10; place++) {
        memcpy(bytes + 2 + place * 8, name, sizeof(name));
        memcpy(bytes + 84 + place * 10, score, sizeof(score));
        bytes[184 + place] = (uint8_t)((place + difficulty) % 10);
        bytes[194 + place] = (uint8_t)(32 + place);
    }
    bytes[194] = 48;
    bytes[82] = difficulty == 2 ? 99 : 18;
    bytes[83] = (uint8_t)(137 + difficulty);
    bytes[204] = (uint8_t)(231 - difficulty);
    bytes[205] = (uint8_t)(73 + difficulty);
}

static void M_Bytes(uint8_t bytes[FILE_SIZE])
{
    for (size_t difficulty = 0; difficulty < 4; difficulty++) {
        M_Plain(bytes + difficulty * SECTION_SIZE, difficulty);
        M_Encrypt(bytes + difficulty * SECTION_SIZE);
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
    HIGH_SCORES high_scores;
    CHECK(Result_Ignore(
        Saves_LoadHighScores(fixture.original, fixture.user, &high_scores)));
    CHECK(!Saves_AreCharactersUnlocked(&high_scores));
    CHECK(!Vfs_Exists(fixture.original, "YUME.NEM"));
    for (size_t difficulty = 0; difficulty < 4; difficulty++) {
        CHECK_EQ_INT(high_scores.lists[difficulty].clear_marker, 18);
        for (size_t place = 0; place < 10; place++) {
            const HIGH_SCORE *const entry =
                &high_scores.lists[difficulty].entries[place];
            CHECK_EQ_STR(entry->name, "........");
            CHECK_EQ_INT(entry->score, 1000 - place * 100);
            CHECK_EQ_INT(entry->continues, 0);
            CHECK_EQ_INT(entry->leading_digit, 0);
            CHECK_EQ_INT(entry->character, 0);
            CHECK_EQ_INT(entry->stage, 1);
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
    HIGH_SCORES high_scores;
    CHECK(Result_Ignore(
        Saves_LoadHighScores(fixture.original, fixture.user, &high_scores)));
    CHECK(Saves_AreCharactersUnlocked(&high_scores));
    for (size_t difficulty = 0; difficulty < 4; difficulty++) {
        const HIGH_SCORE_LIST *const list = &high_scores.lists[difficulty];
        CHECK_EQ_INT(list->reserved, 137 + difficulty);
        CHECK_EQ_INT(list->keys[0], 231 - difficulty);
        CHECK_EQ_INT(list->keys[1], 73 + difficulty);
        for (size_t place = 0; place < 10; place++) {
            const HIGH_SCORE *const entry = &list->entries[place];
            CHECK_EQ_STR(entry->name, "AMNZ09!?");
            CHECK_EQ_INT(entry->score, 12345678);
            CHECK_EQ_INT(entry->continues, 3);
            CHECK_EQ_INT(entry->leading_digit, 4);
            CHECK_EQ_INT(entry->character, (place + difficulty) % 10);
            CHECK_EQ_INT(entry->stage, place == 0 ? 99 : place);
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
    HIGH_SCORES high_scores;
    CHECK(Result_Ignore(
        Saves_LoadHighScores(fixture.original, fixture.user, &high_scores)));
    memcpy(high_scores.lists[3].entries[0].name, "REIMU   ", 9);
    high_scores.lists[3].entries[0].score = 99999999;
    high_scores.lists[3].entries[0].continues = 0;
    high_scores.lists[3].entries[0].stage = 99;
    high_scores.lists[3].clear_marker = 99;
    CHECK(Result_Ignore(Saves_SaveHighScores(fixture.user, &high_scores)));
    Vfs_Destroy(fixture.user);
    fixture.user = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(
        Vfs_MountDir(fixture.user, "", fixture.user_dir, 0, false)));
    HIGH_SCORES loaded;
    CHECK(Result_Ignore(
        Saves_LoadHighScores(fixture.original, fixture.user, &loaded)));
    CHECK(memcmp(&loaded, &high_scores, sizeof(high_scores)) == 0);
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
    HIGH_SCORES high_scores;
    CHECK(Result_Ignore(
        Saves_LoadHighScores(fixture.original, fixture.user, &high_scores)));
    CHECK(!Saves_AreCharactersUnlocked(&high_scores));
    CHECK_EQ_STR(high_scores.lists[0].entries[0].name, "........");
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
    HIGH_SCORES high_scores;
    memset(&high_scores, 0xa5, sizeof(high_scores));
    const HIGH_SCORES before = high_scores;
    CHECK(!Result_Ignore(
        Saves_LoadHighScores(fixture.original, fixture.user, &high_scores)));
    CHECK(memcmp(&high_scores, &before, sizeof(high_scores)) == 0);
    M_CheckFile(fixture.user_dir, bytes, sizeof(bytes));
    M_Write(fixture.user_dir, "YUME.NEM", bytes, sizeof(bytes) - 1);
    CHECK(!Result_Ignore(
        Saves_LoadHighScores(fixture.original, fixture.user, &high_scores)));
    CHECK(memcmp(&high_scores, &before, sizeof(high_scores)) == 0);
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
        HIGH_SCORES high_scores = {};
        const HIGH_SCORES before = high_scores;
        CHECK(!Result_Ignore(Saves_LoadHighScores(
            fixture.original, fixture.user, &high_scores)));
        CHECK(memcmp(&high_scores, &before, sizeof(high_scores)) == 0);
        CHECK(!Vfs_Exists(fixture.user, "YUME.NEM"));
        M_CheckFile(fixture.original_dir, bytes, sizeof(bytes));
    }
    M_Close(&fixture);
}

TEST(read_only_user_storage_can_load_existing_data_but_cannot_create_or_replace)
{
    FIXTURE fixture = M_Open(false);
    HIGH_SCORES high_scores = {};
    const HIGH_SCORES before = high_scores;
    CHECK(!Result_Ignore(
        Saves_LoadHighScores(fixture.original, fixture.user, &high_scores)));
    CHECK(memcmp(&high_scores, &before, sizeof(high_scores)) == 0);
    uint8_t bytes[FILE_SIZE];
    M_Bytes(bytes);
    M_Write(fixture.user_dir, "YUME.NEM", bytes, sizeof(bytes));
    Vfs_Destroy(fixture.user);
    fixture.user = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(
        Vfs_MountDir(fixture.user, "", fixture.user_dir, 0, false)));
    CHECK(Result_Ignore(
        Saves_LoadHighScores(fixture.original, fixture.user, &high_scores)));
    high_scores.lists[0].entries[0].score = 1;
    CHECK(!Result_Ignore(Saves_SaveHighScores(fixture.user, &high_scores)));
    M_CheckFile(fixture.user_dir, bytes, sizeof(bytes));
    M_Close(&fixture);
}

TEST(invalid_native_edits_do_not_replace_the_valid_user_file)
{
    FIXTURE fixture = M_Open(true);
    HIGH_SCORES high_scores;
    CHECK(Result_Ignore(
        Saves_LoadHighScores(fixture.original, fixture.user, &high_scores)));
    char *const path = TestDir_Join(fixture.user_dir, "YUME.NEM");
    char *const before = TestDir_Read(path);
    high_scores.lists[0].entries[0].name[0] = 'a';
    CHECK(!Result_Ignore(Saves_SaveHighScores(fixture.user, &high_scores)));
    M_CheckFile(fixture.user_dir, (const uint8_t *)before, FILE_SIZE);
    Mem_Free(before);
    Mem_Free(path);
    M_Close(&fixture);
}

TEST(failed_temporary_file_creation_keeps_the_previous_scores)
{
    FIXTURE fixture = M_Open(true);
    HIGH_SCORES high_scores;
    CHECK(Result_Ignore(
        Saves_LoadHighScores(fixture.original, fixture.user, &high_scores)));
    char *const path = TestDir_Join(fixture.user_dir, "YUME.NEM");
    char *const before = TestDir_Read(path);
    char *const temporary = TestDir_Join(fixture.user_dir, "YUME.NEM.tmp");
    CHECK(Result_Ignore(File_MakeDir(temporary)));
    high_scores.lists[0].entries[0].score = 12345;
    CHECK(!Result_Ignore(Saves_SaveHighScores(fixture.user, &high_scores)));
    M_CheckFile(fixture.user_dir, (const uint8_t *)before, FILE_SIZE);
    Mem_Free(before);
    Mem_Free(temporary);
    Mem_Free(path);
    M_Close(&fixture);
}

TEST(
    preparing_a_difficulty_draws_three_keys_and_marks_only_an_uncontinued_clear)
{
    FIXTURE fixture = M_Open(true);
    HIGH_SCORES high_scores;
    CHECK(Result_Ignore(
        Saves_LoadHighScores(fixture.original, fixture.user, &high_scores)));
    for (uint8_t credits = 0; credits <= 3; credits++) {
        HIGH_SCORE_LIST *const list = &high_scores.lists[credits];
        RANDOM_STATE random = { .seed = 0x12345678 };
        Saves_PrepareList(list, &random, 99, credits);
        CHECK_EQ_INT(random.seed, 0x3f10cd47);
        CHECK_EQ_INT(list->keys[0], 0x5e);
        CHECK_EQ_INT(list->keys[1], 0x0e);
        CHECK_EQ_INT(list->reserved, 0x10);
        CHECK_EQ_INT(list->clear_marker, credits == 3 ? 99 : 18);
    }
    CHECK(Result_Ignore(Saves_SaveHighScores(fixture.user, &high_scores)));
    HIGH_SCORES loaded;
    CHECK(Result_Ignore(
        Saves_LoadHighScores(fixture.original, fixture.user, &loaded)));
    CHECK(Saves_AreCharactersUnlocked(&loaded));
    for (uint8_t difficulty = 0; difficulty < 4; difficulty++) {
        CHECK_EQ_INT(
            loaded.lists[difficulty].clear_marker, difficulty == 3 ? 99 : 18);
    }
    RANDOM_STATE random = { .seed = 1 };
    Saves_PrepareList(&loaded.lists[0], &random, 8, 3);
    CHECK_EQ_INT(loaded.lists[0].clear_marker, 18);
    Saves_PrepareList(&loaded.lists[3], &random, 4, 0);
    CHECK_EQ_INT(loaded.lists[3].clear_marker, 99);
    M_Close(&fixture);
}
