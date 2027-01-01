#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th09/th09_data.h"
#include "th09/data.h"

#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/io/reader.h"
#include "core/vfs.h"

#include <string.h>

static const TH09_DATA_FILE m_Version = { "th09_0150a.ver", "0150a" };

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

TEST(the_data_files_are_th09_dat_and_thbgm_dat)
{
    CHECK_EQ_INT(DATA_ARCHIVE_COUNT, 2);
    CHECK_EQ_STR(g_DataArchives[0], "th09.dat");
    CHECK_EQ_STR(g_DataArchives[1], "thbgm.dat");
}

TEST(loads_an_archive_file_by_its_name_and_a_loose_file)
{
    char *const directory = TestDir_Prepare("loads");
    const TH09_DATA_FILE files[] = {
        m_Version,
        { "title00.png", "from-archive" },
    };
    Th09Data_WriteArchive(directory, files, 2);
    Th09Data_WriteMusic(directory, nullptr, 0);
    Th09Data_WriteFile(directory, "loose.dat", "from-loose", 10);

    CHECK(Result_Log(Th09Data_Mount(directory), LOG_LEVEL_ERROR));

    READER reader;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "title/title00.png", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "from-archive"));
    Reader_Close(&reader);

    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "loose.dat", VFS_STREAM, &reader),
        LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "from-loose"));
    Reader_Close(&reader);

    Th09Data_Unmount();
    Mem_Free(directory);
}

TEST(an_archive_file_wins_over_a_loose_file_of_the_same_name)
{
    char *const directory = TestDir_Prepare("archive_wins");
    const TH09_DATA_FILE files[] = {
        m_Version,
        { "same.txt", "archive-version" },
    };
    Th09Data_WriteArchive(directory, files, 2);
    Th09Data_WriteMusic(directory, nullptr, 0);
    Th09Data_WriteFile(directory, "same.txt", "loose-version", 13);

    CHECK(Result_Log(Th09Data_Mount(directory), LOG_LEVEL_ERROR));
    READER reader;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "same.txt", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "archive-version"));
    Reader_Close(&reader);

    Th09Data_Unmount();
    Mem_Free(directory);
}

TEST(a_missing_archive_fails_naming_it)
{
    char *const directory = TestDir_Prepare("missing_archive");
    const RESULT result = Th09Data_Mount(directory);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "th09.dat") != nullptr);
    Result_Ignore(result);
    Th09Data_Unmount();
    Mem_Free(directory);
}

TEST(an_archive_without_the_version_file_fails_naming_it)
{
    char *const directory = TestDir_Prepare("no_version");
    const TH09_DATA_FILE file = { "th09_0100a.ver", "0100a" };
    Th09Data_WriteArchive(directory, &file, 1);

    const RESULT result = Th09Data_Mount(directory);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "th09_0150a.ver") != nullptr);
    Result_Ignore(result);
    Th09Data_Unmount();
    Mem_Free(directory);
}

TEST(a_missing_thbgm_dat_fails_naming_it)
{
    char *const directory = TestDir_Prepare("no_music");
    Th09Data_WriteArchive(directory, &m_Version, 1);
    const RESULT result = Th09Data_Mount(directory);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "thbgm.dat") != nullptr);
    Result_Ignore(result);
    Th09Data_Unmount();
    Mem_Free(directory);
}

TEST(a_thbgm_dat_of_another_game_fails)
{
    char *const directory = TestDir_Prepare("other_music");
    Th09Data_WriteArchive(directory, &m_Version, 1);
    const uint8_t headers[][16] = {
        { 'Z', 'W', 'A', 'V', 2, 0, 0, 0, 0, 9, 0, 0 },
        { 'Z', 'W', 'A', 'V', 1, 0, 0, 0, 0, 8, 0, 0 },
        { 'Z', 'W', 'A', 'X', 1, 0, 0, 0, 0, 9, 0, 0 },
    };
    for (size_t i = 0; i < ARRAY_SIZE(headers); i++) {
        Th09Data_WriteFile(directory, "thbgm.dat", headers[i], 16);
        const RESULT result = Th09Data_Mount(directory);
        CHECK(!IS_OK(result));
        CHECK(strstr(result.message, "thbgm.dat") != nullptr);
        Result_Ignore(result);
        Th09Data_Unmount();
    }
    Th09Data_WriteFile(directory, "thbgm.dat", "ZWAV", 4);
    CHECK(!Result_Ignore(Th09Data_Mount(directory)));
    Th09Data_Unmount();
    Mem_Free(directory);
}
