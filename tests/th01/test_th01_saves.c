#include "tests/test.h"
#include "tests/test_dir.h"
#include "th01/assets/loaders/saves.h"

#include "core/base/memory.h"
#include "core/hash/sha256.h"
#include "core/io/reader.h"

#include <limits.h>
#include <string.h>

static VFS *M_UserFiles(const char *const directory)
{
    VFS *const vfs = Vfs_Create(&g_HeapAllocator);
    CHECK(
        Result_Log(Vfs_MountDir(vfs, "", directory, 0, true), LOG_LEVEL_ERROR));
    return vfs;
}

static uint8_t *M_ReadFile(const char *const path, size_t *const size)
{
    READER reader;
    CHECK(Result_Ignore(Reader_OpenFile(&reader, path)));
    *size = Reader_Size(&reader);
    uint8_t *const bytes = Mem_Alloc(*size);
    Reader_ReadBytes(&reader, bytes, *size);
    CHECK(Result_Ignore(Reader_Result(&reader)));
    Reader_Close(&reader);
    return bytes;
}

static HIGH_SCORE_LIST M_Defaults(void)
{
    VFS *const user_files = Vfs_Create(&g_HeapAllocator);
    HIGH_SCORES high_scores;
    CHECK(
        Result_Ignore(Saves_LoadHighScores(nullptr, user_files, &high_scores)));
    Vfs_Destroy(user_files);
    return high_scores.lists[0];
}

// Returns the bytes that Saves_SaveHighScores writes for list.
static uint8_t *M_Encode(const HIGH_SCORE_LIST *const list, size_t *const size)
{
    char *const directory = TestDir_Prepare("encode");
    VFS *const user_files = M_UserFiles(directory);
    HIGH_SCORES high_scores;
    CHECK(
        Result_Ignore(Saves_LoadHighScores(nullptr, user_files, &high_scores)));
    high_scores.lists[0] = *list;
    const RESULT saved = Saves_SaveHighScores(user_files, &high_scores);
    CHECK(Result_Log(saved, LOG_LEVEL_ERROR));
    char *const path = TestDir_Join(directory, "REYHIES.DAT");
    uint8_t *const bytes = M_ReadFile(path, size);
    Mem_Free(path);
    Vfs_Destroy(user_files);
    Mem_Free(directory);
    return bytes;
}

// Loads bytes as the original REYHINO.DAT into out.
static RESULT M_Decode(
    const uint8_t *const bytes, const size_t size, HIGH_SCORE_LIST *const out)
{
    char *const original_dir = TestDir_Prepare("decode-original");
    char *const user_dir = TestDir_Prepare("decode-user");
    char *const path = TestDir_Join(original_dir, "REYHINO.DAT");
    TestDir_Write(path, bytes, size);
    VFS *const original = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(Vfs_MountDir(original, "", original_dir, 0, false)));
    VFS *const user_files = M_UserFiles(user_dir);
    HIGH_SCORES high_scores;
    const RESULT result =
        Saves_LoadHighScores(original, user_files, &high_scores);
    *out = high_scores.lists[1];
    Vfs_Destroy(user_files);
    Vfs_Destroy(original);
    Mem_Free(path);
    Mem_Free(user_dir);
    Mem_Free(original_dir);
    return result;
}

TEST(defaults_and_original_round_trip)
{
    const HIGH_SCORE_LIST list = M_Defaults();
    size_t size;
    uint8_t *const bytes = M_Encode(&list, &size);
    CHECK_EQ_INT(size, SCORE_FILE_SIZE);
    char hash[SHA256_HEX_SIZE];
    Sha256_ComputeHex(bytes, size, hash);
    CHECK_EQ_STR(
        hash,
        "236cca73c49435551cc3978a2f7ce6b349b3cd9c55d5b5aa811ed2ffdf9b5bd1");
    CHECK(memcmp(bytes, "HISCORE", 7) == 0);
    for (int32_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        CHECK_EQ_INT(list.entries[i].score, 1000 - i * 100);
        CHECK_EQ_INT(list.entries[i].stage, 10 - i);
        CHECK_EQ_STR(list.entries[i].name, "東方★靈異伝　　");
        CHECK_EQ_STR(list.entries[i].route, "無");
    }
    HIGH_SCORE_LIST decoded;
    CHECK(Result_Ignore(M_Decode(bytes, size, &decoded)));
    CHECK(memcmp(&list, &decoded, sizeof(list)) == 0);
    Mem_Free(bytes);
}

TEST(all_truncations_and_invalid_names_fall_back_to_defaults)
{
    const HIGH_SCORE_LIST list = M_Defaults();
    HIGH_SCORE_LIST changed = list;
    changed.entries[0].score = 12345;
    size_t size;
    uint8_t *const bytes = M_Encode(&changed, &size);
    for (size_t length = 0; length < size; length++) {
        HIGH_SCORE_LIST out;
        CHECK(!Result_Ignore(M_Decode(bytes, length, &out)));
        CHECK(memcmp(&list, &out, sizeof(list)) == 0);
    }
    bytes[7] = 0x9c;
    HIGH_SCORE_LIST out;
    CHECK(!Result_Ignore(M_Decode(bytes, size, &out)));
    CHECK(memcmp(&list, &out, sizeof(list)) == 0);
    Mem_Free(bytes);
}

TEST(signature_checks_only_first_four_bytes_and_ignores_trailing_data)
{
    const HIGH_SCORE_LIST list = M_Defaults();
    size_t size;
    uint8_t *const encoded = M_Encode(&list, &size);
    uint8_t *const bytes = Mem_Alloc(size + 3);
    memcpy(bytes, encoded, size);
    memset(bytes + size, 0xff, 3);
    bytes[4] = 0;
    bytes[5] = 0xff;
    bytes[6] = 1;
    HIGH_SCORE_LIST out;
    CHECK(Result_Ignore(M_Decode(bytes, size + 3, &out)));
    for (int32_t i = 0; i < 4; i++) {
        bytes[i] ^= 1;
        CHECK(!Result_Ignore(M_Decode(bytes, size, &out)));
        bytes[i] ^= 1;
    }
    Mem_Free(bytes);
    Mem_Free(encoded);
}

TEST(signed_insertion_ties_precede_existing_entries)
{
    HIGH_SCORE_LIST list = M_Defaults();
    HIGH_SCORE entry = list.entries[4];
    strcpy(entry.name, "                ");
    strcpy(entry.route, "地");
    entry.stage = 60;
    CHECK_EQ_INT(Saves_InsertHighScore(&list, &entry), 4);
    CHECK_EQ_STR(list.entries[4].name, "                ");
    CHECK_EQ_STR(list.entries[4].route, "地");
    CHECK_EQ_INT(list.entries[5].score, entry.score);
    entry.score = INT32_MIN;
    CHECK_EQ_INT(Saves_InsertHighScore(&list, &entry), HIGH_SCORE_LIST_SIZE);
    entry.score = INT32_MAX;
    CHECK_EQ_INT(Saves_InsertHighScore(&list, &entry), 0);
    size_t size;
    uint8_t *const bytes = M_Encode(&list, &size);
    HIGH_SCORE_LIST out;
    CHECK(Result_Ignore(M_Decode(bytes, size, &out)));
    CHECK_EQ_STR(out.entries[0].name, "                ");
    CHECK_EQ_INT(out.entries[0].score, INT32_MAX);
    Mem_Free(bytes);
}

TEST(user_directory_takes_priority_and_originals_stay_unchanged)
{
    char *const original_dir = TestDir_Prepare("original");
    char *const user_dir = TestDir_Prepare("user");
    VFS *const user_files = M_UserFiles(user_dir);
    HIGH_SCORE_LIST list = M_Defaults();
    list.entries[0].score = 12345;
    size_t size;
    uint8_t *const bytes = M_Encode(&list, &size);
    char *const original = TestDir_Join(original_dir, "REYHINO.DAT");
    TestDir_Write(original, bytes, size);
    VFS *const vfs = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(Vfs_MountDir(vfs, "", original_dir, 0, false)));
    HIGH_SCORES high_scores;
    CHECK(Result_Ignore(Saves_LoadHighScores(vfs, user_files, &high_scores)));
    CHECK_EQ_INT(high_scores.lists[1].entries[0].score, 12345);
    high_scores.lists[1].entries[0].score = 54321;
    high_scores.files[1] = HIGH_SCORE_FILE_UNSAVED;
    CHECK(Result_Ignore(Saves_SaveHighScores(user_files, &high_scores)));
    CHECK_EQ_INT(high_scores.files[1], HIGH_SCORE_FILE_SAVED);
    CHECK(Result_Ignore(Saves_LoadHighScores(vfs, user_files, &high_scores)));
    CHECK_EQ_INT(high_scores.lists[1].entries[0].score, 54321);
    size_t original_size;
    uint8_t *const restored = M_ReadFile(original, &original_size);
    CHECK_EQ_INT(original_size, size);
    CHECK(memcmp(restored, bytes, size) == 0);
    Mem_Free(restored);
    char *const native = TestDir_Join(user_dir, "REYHINO.DAT");
    TestDir_Write(native, "broken", 6);
    CHECK(!Result_Ignore(Saves_LoadHighScores(vfs, user_files, &high_scores)));
    CHECK_EQ_INT(high_scores.files[1], HIGH_SCORE_FILE_BROKEN);
    CHECK(Result_Ignore(Saves_SaveHighScores(user_files, &high_scores)));
    READER reader;
    CHECK(Result_Ignore(Reader_OpenFile(&reader, native)));
    CHECK_EQ_INT(Reader_Size(&reader), 6);
    Reader_Close(&reader);
    Vfs_Destroy(vfs);
    Mem_Free(bytes);
    Mem_Free(native);
    Mem_Free(original);
    Vfs_Destroy(user_files);
    Mem_Free(user_dir);
    Mem_Free(original_dir);
}

TEST(failed_write_consumes_request_without_changing_simulation)
{
    char *const directory = TestDir_Prepare("failure");
    VFS *const user_files = Vfs_Create(&g_HeapAllocator);
    HIGH_SCORES high_scores;
    CHECK(
        Result_Ignore(Saves_LoadHighScores(nullptr, user_files, &high_scores)));
    const HIGH_SCORE_LIST before = high_scores.lists[0];
    high_scores.files[0] = HIGH_SCORE_FILE_UNSAVED;
    CHECK(!Result_Ignore(Saves_SaveHighScores(user_files, &high_scores)));
    CHECK_EQ_INT(high_scores.files[0], HIGH_SCORE_FILE_SAVED);
    CHECK(memcmp(&before, &high_scores.lists[0], sizeof(before)) == 0);
    CHECK(Result_Ignore(Saves_SaveHighScores(user_files, &high_scores)));
    Vfs_Destroy(user_files);
    Mem_Free(directory);
}

TEST(missing_native_tables_queue_default_creation)
{
    char *const directory = TestDir_Prepare("create");
    VFS *const user_files = M_UserFiles(directory);
    HIGH_SCORES high_scores;
    CHECK(
        Result_Ignore(Saves_LoadHighScores(nullptr, user_files, &high_scores)));
    for (int32_t difficulty = 0; difficulty < HIGH_SCORE_LIST_COUNT;
         difficulty++) {
        CHECK(high_scores.files[difficulty] == HIGH_SCORE_FILE_UNSAVED);
    }
    CHECK(Result_Ignore(Saves_SaveHighScores(user_files, &high_scores)));
    static const char *const files[HIGH_SCORE_LIST_COUNT] = {
        "REYHIES.DAT",
        "REYHINO.DAT",
        "REYHIHA.DAT",
        "REYHILU.DAT",
    };
    for (int32_t difficulty = 0; difficulty < HIGH_SCORE_LIST_COUNT;
         difficulty++) {
        char *const path = TestDir_Join(directory, files[difficulty]);
        size_t size;
        Mem_Free(M_ReadFile(path, &size));
        CHECK_EQ_INT(size, SCORE_FILE_SIZE);
        Mem_Free(path);
    }
    CHECK(
        Result_Ignore(Saves_LoadHighScores(nullptr, user_files, &high_scores)));
    for (int32_t difficulty = 0; difficulty < HIGH_SCORE_LIST_COUNT;
         difficulty++) {
        CHECK_EQ_INT(high_scores.files[difficulty], HIGH_SCORE_FILE_SAVED);
        CHECK_EQ_INT(high_scores.lists[difficulty].entries[0].score, 1000);
    }
    Vfs_Destroy(user_files);
    Mem_Free(directory);
}

TEST(invalid_queued_name_does_not_replace_a_valid_file)
{
    char *const directory = TestDir_Prepare("invalid-save");
    VFS *const user_files = M_UserFiles(directory);
    HIGH_SCORES high_scores;
    CHECK(
        Result_Ignore(Saves_LoadHighScores(nullptr, user_files, &high_scores)));
    CHECK(Result_Ignore(Saves_SaveHighScores(user_files, &high_scores)));
    strcpy(high_scores.lists[0].entries[0].name, "short");
    high_scores.files[0] = HIGH_SCORE_FILE_UNSAVED;
    CHECK(!Result_Ignore(Saves_SaveHighScores(user_files, &high_scores)));
    CHECK(
        Result_Ignore(Saves_LoadHighScores(nullptr, user_files, &high_scores)));
    CHECK_EQ_STR(high_scores.lists[0].entries[0].name, "東方★靈異伝　　");
    Vfs_Destroy(user_files);
    Mem_Free(directory);
}

TEST(existing_lowercase_native_file_keeps_its_spelling)
{
    char *const directory = TestDir_Prepare("lowercase");
    VFS *const user_files = M_UserFiles(directory);
    char *const path = TestDir_Join(directory, "reyhies.dat");
    const HIGH_SCORE_LIST list = M_Defaults();
    size_t size;
    uint8_t *const bytes = M_Encode(&list, &size);
    TestDir_Write(path, bytes, size);
    Mem_Free(bytes);
    HIGH_SCORES high_scores;
    CHECK(
        Result_Ignore(Saves_LoadHighScores(nullptr, user_files, &high_scores)));
    high_scores.lists[0].entries[0].score = 45678;
    high_scores.files[0] = HIGH_SCORE_FILE_UNSAVED;
    CHECK(Result_Ignore(Saves_SaveHighScores(user_files, &high_scores)));
    CHECK(
        Result_Ignore(Saves_LoadHighScores(nullptr, user_files, &high_scores)));
    CHECK_EQ_INT(high_scores.lists[0].entries[0].score, 45678);
    Mem_Free(path);
    Vfs_Destroy(user_files);
    Mem_Free(directory);
}
