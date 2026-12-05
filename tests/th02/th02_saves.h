#pragma once

// Runs th02/assets/loaders/saves.c's score codec through Saves_SaveScores and
// Saves_LoadScores over a test directory, for tests of HUUHI.DAT.

#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th02/fakes/program.h"
#include "th02/assets/loaders/saves.h"
#include "th02/scenes/scores.h"

#include "core/base/memory.h"
#include "core/io/reader.h"

#include <string.h>

static inline VFS *TestSaves_Mount(const char *const name)
{
    char *const directory = TestDir_Prepare(name);
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, true)));
    Mem_Free(directory);
    return files;
}

// Loads bytes as the user's HUUHI.DAT; a failure leaves out unchanged.
static inline RESULT TestSaves_Decode(
    const uint8_t *const bytes, const size_t size, HIGH_SCORES *const out)
{
    VFS *const original = TestSaves_Mount("saves-original");
    VFS *const user = TestSaves_Mount("saves-user");
    CHECK(Result_Ignore(Vfs_Write(user, "HUUHI.DAT", bytes, size)));
    const RESULT result = Saves_LoadScores(original, user, out);
    Vfs_Destroy(user);
    Vfs_Destroy(original);
    return result;
}

// Fills scores with the factory tables of a first launch.
static inline void TestSaves_Defaults(HIGH_SCORES *const scores)
{
    VFS *const original = TestSaves_Mount("saves-original");
    VFS *const user = TestSaves_Mount("saves-user");
    CHECK(Result_Ignore(Saves_LoadScores(original, user, scores)));
    Vfs_Destroy(user);
    Vfs_Destroy(original);
}

// Returns the HUUHI.DAT bytes of scores; Mem_Free releases them.
static inline uint8_t *TestSaves_Encode(
    const HIGH_SCORES *const scores, size_t *const size)
{
    VFS *const user = TestSaves_Mount("saves-user");
    CHECK(Result_Ignore(Saves_SaveScores(user, scores)));
    READER reader;
    CHECK(Result_Ignore(Vfs_Open(user, "HUUHI.DAT", VFS_IN_MEMORY, &reader)));
    *size = Reader_Remaining(&reader);
    uint8_t *const bytes = Mem_Alloc(*size);
    Reader_ReadBytes(&reader, bytes, *size);
    Reader_Close(&reader);
    Vfs_Destroy(user);
    return bytes;
}

// Loads scores into the scores scene through its init, as the user's
// HUUHI.DAT, or the factory tables when scores is nullptr.
static inline void TestSaves_InitScores(const HIGH_SCORES *const scores)
{
    VFS *const files = fake_ProgramFiles;
    VFS *const user_files = fake_ProgramUserFiles;
    fake_ProgramFiles = TestSaves_Mount("saves-original");
    fake_ProgramUserFiles = TestSaves_Mount("saves-user");
    if (scores != nullptr) {
        size_t size;
        uint8_t *const bytes = TestSaves_Encode(scores, &size);
        CHECK(Result_Ignore(
            Vfs_Write(fake_ProgramUserFiles, "HUUHI.DAT", bytes, size)));
        Mem_Free(bytes);
    }
    CHECK(Result_Ignore(g_SceneScoreBrowse.init()));
    Vfs_Destroy(fake_ProgramUserFiles);
    Vfs_Destroy(fake_ProgramFiles);
    fake_ProgramFiles = files;
    fake_ProgramUserFiles = user_files;
}
