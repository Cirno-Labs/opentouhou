#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_data.h"
#include "th095/data.h"

#include "core/archive.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/io/reader.h"
#include "core/vfs.h"

#include <string.h>

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };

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

TEST(the_data_files_are_th095_dat_and_thbgm_dat)
{
    CHECK_EQ_INT(DATA_ARCHIVE_COUNT, 2);
    CHECK_EQ_STR(g_DataArchives[0], "th095.dat");
    CHECK_EQ_STR(g_DataArchives[1], "thbgm.dat");
}

TEST(loads_an_archive_file_by_its_name_and_a_loose_file)
{
    char *const directory = TestDir_Prepare("loads");
    const TH095_DATA_FILE files[] = {
        m_Version,
        { "title00.png", "from-archive" },
    };
    Th095Data_WriteArchive(directory, files, 2);
    Th095Data_WriteFile(directory, "loose.dat", "from-loose", 10);

    CHECK(Result_Log(Th095Data_Mount(directory), LOG_LEVEL_ERROR));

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

    Th095Data_Unmount();
    Mem_Free(directory);
}

TEST(an_archive_file_wins_over_a_loose_file_of_the_same_name)
{
    char *const directory = TestDir_Prepare("archive_wins");
    const TH095_DATA_FILE files[] = {
        m_Version,
        { "same.txt", "archive-version" },
    };
    Th095Data_WriteArchive(directory, files, 2);
    Th095Data_WriteFile(directory, "same.txt", "loose-version", 13);

    CHECK(Result_Log(Th095Data_Mount(directory), LOG_LEVEL_ERROR));
    READER reader;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "same.txt", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "archive-version"));
    Reader_Close(&reader);

    Th095Data_Unmount();
    Mem_Free(directory);
}

TEST(a_missing_archive_fails_naming_it)
{
    char *const directory = TestDir_Prepare("missing_archive");
    const RESULT result = Th095Data_Mount(directory);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "th095.dat") != nullptr);
    Result_Ignore(result);
    Th095Data_Unmount();
    Mem_Free(directory);
}

TEST(an_archive_without_the_version_file_fails_naming_it)
{
    char *const directory = TestDir_Prepare("no_version");
    const TH095_DATA_FILE file = { "th095_0102b.ver", "0102b" };
    Th095Data_WriteArchive(directory, &file, 1);

    const RESULT result = Th095Data_Mount(directory);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "th095_0102a.ver") != nullptr);
    Result_Ignore(result);
    Th095Data_Unmount();
    Mem_Free(directory);
}
