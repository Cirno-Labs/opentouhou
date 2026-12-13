#include "tests/msg_check.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th07/th07_data.h"
#include "th07/data.h"

#include "core/base/memory.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/io/reader.h"
#include "core/vfs.h"

#include <stdlib.h>
#include <string.h>

static const TH07_DATA_FILE m_Version = { "th07_0100b.ver", "0100b" };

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

TEST(the_data_files_are_th07_dat_and_thbgm_dat)
{
    CHECK_EQ_INT(DATA_ARCHIVE_COUNT, 2);
    CHECK_EQ_STR(g_DataArchives[0], "th07.dat");
    CHECK_EQ_STR(g_DataArchives[1], "thbgm.dat");
}

TEST(loads_an_archive_file_by_its_name_and_a_loose_file)
{
    char *const directory = TestDir_Prepare("loads");
    const TH07_DATA_FILE files[] = {
        m_Version,
        { "text.anm", "from-archive" },
    };
    Th07Data_WriteArchive(directory, files, 2);
    Th07Data_WriteMusic(directory, nullptr, 0);
    Th07Data_WriteFile(directory, "loose.dat", "from-loose", 10);

    CHECK(Result_Log(Th07Data_Mount(directory), LOG_LEVEL_ERROR));

    READER reader;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "data/text.anm", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "from-archive"));
    Reader_Close(&reader);

    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "loose.dat", VFS_STREAM, &reader),
        LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "from-loose"));
    Reader_Close(&reader);

    Th07Data_Unmount();
    Mem_Free(directory);
}

TEST(an_archive_file_wins_over_a_loose_file_of_the_same_name)
{
    char *const directory = TestDir_Prepare("archive_wins");
    const TH07_DATA_FILE files[] = {
        m_Version,
        { "same.txt", "archive-version" },
    };
    Th07Data_WriteArchive(directory, files, 2);
    Th07Data_WriteMusic(directory, nullptr, 0);
    Th07Data_WriteFile(directory, "same.txt", "loose-version", 13);

    CHECK(Result_Log(Th07Data_Mount(directory), LOG_LEVEL_ERROR));
    READER reader;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "same.txt", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "archive-version"));
    Reader_Close(&reader);

    Th07Data_Unmount();
    Mem_Free(directory);
}

TEST(a_missing_archive_fails_naming_it)
{
    char *const directory = TestDir_Prepare("missing_archive");
    const RESULT result = Th07Data_Mount(directory);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "th07.dat") != nullptr);
    Result_Ignore(result);
    Th07Data_Unmount();
    Mem_Free(directory);
}

TEST(an_archive_without_the_version_file_fails_naming_it)
{
    char *const directory = TestDir_Prepare("no_version");
    const TH07_DATA_FILE file = { "th07_0100a.ver", "0100a" };
    Th07Data_WriteArchive(directory, &file, 1);

    const RESULT result = Th07Data_Mount(directory);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "th07_0100b.ver") != nullptr);
    Result_Ignore(result);
    Th07Data_Unmount();
    Mem_Free(directory);
}

TEST(a_missing_thbgm_dat_fails_naming_it)
{
    char *const directory = TestDir_Prepare("no_music");
    Th07Data_WriteArchive(directory, &m_Version, 1);
    const RESULT result = Th07Data_Mount(directory);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "thbgm.dat") != nullptr);
    Result_Ignore(result);
    Th07Data_Unmount();
    Mem_Free(directory);
}

TEST(a_thbgm_dat_of_another_version_fails)
{
    char *const directory = TestDir_Prepare("other_music");
    Th07Data_WriteArchive(directory, &m_Version, 1);
    const uint8_t headers[][16] = {
        { 'Z', 'W', 'A', 'V', 2, 0, 0, 0, 0, 7, 0, 0 },
        { 'Z', 'W', 'A', 'V', 1, 0, 0, 0, 0, 8, 0, 0 },
        { 'Z', 'W', 'A', 'X', 1, 0, 0, 0, 0, 7, 0, 0 },
    };
    for (size_t i = 0; i < ARRAY_SIZE(headers); i++) {
        Th07Data_WriteFile(directory, "thbgm.dat", headers[i], 16);
        const RESULT result = Th07Data_Mount(directory);
        CHECK(!IS_OK(result));
        CHECK(strstr(result.message, "thbgm.dat") != nullptr);
        Result_Ignore(result);
        Th07Data_Unmount();
    }
    Th07Data_WriteFile(directory, "thbgm.dat", "ZWAV", 4);
    CHECK(!Result_Ignore(Th07Data_Mount(directory)));
    Th07Data_Unmount();
    Mem_Free(directory);
}

// Writes each dialogue file of the retail data in $TH07_DATA as thcrap's
// dialogue patches do, and checks that the game reads the same script back.
TEST(retail_dialogue_reads_back_the_same_after_writing)
{
    const char *const dir = getenv("TH07_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH07_DATA names no folder of th07 1.00b");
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
    Th07Data_Unmount();
}
