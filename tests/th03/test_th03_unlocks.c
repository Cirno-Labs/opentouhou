#include "tests/test.h"
#include "tests/test_dir.h"
#include "th03/assets/loaders/saves.h"

static void M_Section(uint8_t bytes[206], const bool clear)
{
    memset(bytes, 0, 206);
    bytes[82] = clear ? 99 : 18;
    memset(bytes + 84, 32, 100);
    memset(bytes + 194, 33, 10);
    bytes[204] = 231;
    bytes[205] = 73;
    uint16_t sum = 0;
    for (size_t i = 2; i < 206; i++) {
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

static RESULT M_LoadUnlocks(VFS *original, VFS *user, bool *unlocked)
{
    *unlocked = false;
    HIGH_SCORES scores;
    MUST(Saves_LoadHighScores(original, user, &scores));
    *unlocked = Saves_AreCharactersUnlocked(&scores);
    return OK;
}

TEST(all_sections_must_validate_before_any_clear_unlocks_characters)
{
    char *const directory = TestDir_Prepare("encrypted");
    char *const path = TestDir_Join(directory, "YUME.NEM");
    VFS *const original = Vfs_Create(&g_HeapAllocator);
    VFS *const user = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(Vfs_MountDir(user, "", directory, 0, true)));
    uint8_t bytes[824];
    for (size_t clear_difficulty = 0; clear_difficulty < 4;
         clear_difficulty++) {
        for (size_t difficulty = 0; difficulty < 4; difficulty++) {
            M_Section(bytes + difficulty * 206, difficulty == clear_difficulty);
        }
        TestDir_Write(path, bytes, sizeof(bytes));
        bool unlocked = false;
        CHECK(Result_Ignore(M_LoadUnlocks(original, user, &unlocked)));
        CHECK(unlocked);
    }
    bytes[3 * 206] ^= 1;
    TestDir_Write(path, bytes, sizeof(bytes));
    bool unlocked = true;
    CHECK(!Result_Ignore(M_LoadUnlocks(original, user, &unlocked)));
    CHECK(!unlocked);
    TestDir_Write(path, bytes, sizeof(bytes) - 1);
    CHECK(!Result_Ignore(M_LoadUnlocks(original, user, &unlocked)));
    Vfs_Destroy(user);
    Vfs_Destroy(original);
    Mem_Free(path);
    Mem_Free(directory);
}

TEST(a_user_file_has_precedence_over_original_unlocks)
{
    char *const original_dir = TestDir_Prepare("original");
    char *const user_dir = TestDir_Prepare("user");
    char *const original_path = TestDir_Join(original_dir, "YUME.NEM");
    char *const user_path = TestDir_Join(user_dir, "YUME.NEM");
    uint8_t bytes[824];
    for (size_t difficulty = 0; difficulty < 4; difficulty++) {
        M_Section(bytes + difficulty * 206, true);
    }
    TestDir_Write(original_path, bytes, sizeof(bytes));
    for (size_t difficulty = 0; difficulty < 4; difficulty++) {
        M_Section(bytes + difficulty * 206, false);
    }
    TestDir_Write(user_path, bytes, sizeof(bytes));
    VFS *const original = Vfs_Create(&g_HeapAllocator);
    VFS *const user = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(Vfs_MountDir(original, "", original_dir, 0, false)));
    CHECK(Result_Ignore(Vfs_MountDir(user, "", user_dir, 0, false)));
    bool unlocked = true;
    CHECK(Result_Ignore(M_LoadUnlocks(original, user, &unlocked)));
    CHECK(!unlocked);
    Vfs_Destroy(user);
    Vfs_Destroy(original);
    Mem_Free(user_path);
    Mem_Free(original_path);
    Mem_Free(user_dir);
    Mem_Free(original_dir);
}
