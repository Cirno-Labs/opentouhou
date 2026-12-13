#include "tests/msg_check.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th06/th06_data.h"
#include "th06/data.h"

#include "core/base/memory.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/io/reader.h"
#include "core/vfs.h"

#include <stdlib.h>
#include <string.h>

static bool M_ReadsAs(READER *const reader, const char *const expected)
{
    const size_t size = Reader_Size(reader);
    char *const buffer = Mem_Alloc(size + 1);
    Reader_ReadBytes(reader, buffer, size);
    buffer[size] = '\0';
    const bool matches = strcmp(buffer, expected) == 0;
    Mem_Free(buffer);
    return matches && Result_Ignore(Reader_Result(reader));
}

TEST(all_six_present_loads_an_archive_file_and_a_loose_file)
{
    char *const directory = TestDir_Prepare("all_six");
    Th06Data_WriteArchives(directory, 4);
    const TH06_DATA_FILE files[] = {
        { "ver0102.dat", "1.02h" },
        { "card.txt", "from-archive" },
    };
    Th06Data_WriteArchive(directory, g_Th06Archives[4], files, 2);
    Th06Data_WriteFile(directory, "extra.txt", "from-loose", 10);

    CHECK(Result_Log(Th06Data_Mount(directory), LOG_LEVEL_ERROR));

    READER reader;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "card.txt", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "from-archive"));
    Reader_Close(&reader);

    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "extra.txt", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "from-loose"));
    Reader_Close(&reader);

    Th06Data_Unmount();
    Mem_Free(directory);
}

TEST(an_archive_file_wins_over_a_loose_file_of_the_same_name)
{
    char *const directory = TestDir_Prepare("archive_wins");
    Th06Data_WriteArchives(directory, 0);
    const TH06_DATA_FILE files[] = {
        { "ver0102.dat", "1.02h" },
        { "same.txt", "archive-version" },
    };
    Th06Data_WriteArchive(directory, g_Th06Archives[0], files, 2);
    Th06Data_WriteFile(directory, "same.txt", "loose-version", 13);

    CHECK(Result_Log(Th06Data_Mount(directory), LOG_LEVEL_ERROR));

    READER reader;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "same.txt", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "archive-version"));
    Reader_Close(&reader);

    Th06Data_Unmount();
    Mem_Free(directory);
}

TEST(stream_opens_an_archive_file_and_a_loose_file)
{
    char *const directory = TestDir_Prepare("stream");
    Th06Data_WriteArchives(directory, 2);
    const TH06_DATA_FILE files[] = {
        { "ver0102.dat", "1.02h" },
        { "th06_01.pos", "from-archive" },
    };
    Th06Data_WriteArchive(directory, g_Th06Archives[2], files, 2);
    Th06Data_WriteFile(directory, "th06_01.wav", "from-loose", 10);

    CHECK(Result_Log(Th06Data_Mount(directory), LOG_LEVEL_ERROR));

    READER reader;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "bgm/th06_01.pos", VFS_STREAM, &reader),
        LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "from-archive"));
    Reader_Close(&reader);

    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "th06_01.wav", VFS_STREAM, &reader),
        LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "from-loose"));
    Reader_Close(&reader);

    Th06Data_Unmount();
    Mem_Free(directory);
}

TEST(a_missing_archive_fails_naming_it)
{
    char *const directory = TestDir_Prepare("missing_archive");
    Th06Data_WriteArchives(directory, 1);

    const RESULT result = Th06Data_Mount(directory);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, g_Th06Archives[1]) != nullptr);
    Result_Ignore(result);
    Th06Data_Unmount();
    Mem_Free(directory);
}

TEST(an_archive_without_ver0102_fails_naming_it)
{
    char *const directory = TestDir_Prepare("no_version");
    Th06Data_WriteArchives(directory, 3);
    const TH06_DATA_FILE file = { "other.txt", "no version here" };
    Th06Data_WriteArchive(directory, g_Th06Archives[3], &file, 1);

    const RESULT result = Th06Data_Mount(directory);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, g_Th06Archives[3]) != nullptr);
    Result_Ignore(result);
    Th06Data_Unmount();
    Mem_Free(directory);
}

TEST(unmount_without_mount_is_safe)
{
    Th06Data_Unmount();
}

// Writes each dialogue file of the retail data in $TH06_DATA as thcrap's
// dialogue patches do, and checks that the game reads the same script back.
TEST(retail_dialogue_reads_back_the_same_after_writing)
{
    const char *const dir = getenv("TH06_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH06_DATA names no folder of th06 1.02h");
    }
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    const MSG_LIMITS limits = {
        .last_op = UINT8_MAX,
        .song_count = INT32_MAX,
        .song_stops = true,
        .side_count = INT16_MAX,
        .interrupt_count = INT16_MAX,
        .text_key = 0,
    };
    CHECK(MsgCheck_RereadAll(Host_GetFiles(), &limits) > 0);
    Th06Data_Unmount();
}
