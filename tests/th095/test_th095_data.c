#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_data.h"
#include "th095/data.h"

#include "core/archive.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/io/reader.h"
#include "core/vfs.h"

#include <stdio.h>
#include <stdlib.h>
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

// Returns the folder of the retail data that $TH095_DATA names, or skips
// the test when it is unset.
static const char *M_GetRetailDir(void)
{
    const char *const dir = getenv("TH095_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH095_DATA names no folder of th095 1.02a");
    }
    return dir;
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

// Also checks that no two entries share a name: the lookup finds the later
// one of two, and the original the earlier one.
TEST(every_entry_of_the_retail_archive_decodes)
{
    const char *const dir = M_GetRetailDir();
    char path[1024];
    snprintf(path, sizeof(path), "%s/th095.dat", dir);
    READER file;
    CHECK(Result_Log(Reader_OpenFile(&file, path), LOG_LEVEL_ERROR));
    ARCHIVE *archive;
    CHECK(Result_Log(
        Archive_Open(&g_DataFormat, &file, &g_HeapAllocator, &archive),
        LOG_LEVEL_ERROR));
    const int32_t count = Archive_GetCount(archive);
    CHECK(count > 0);
    for (int32_t i = 0; i < count; i++) {
        const ARCHIVE_ENTRY *const entry = Archive_GetEntry(archive, i);
        const char *const name = ArchiveEntry_GetName(entry);
        CHECK(Archive_Find(archive, name) == entry);
        const size_t size = ArchiveEntry_GetSize(entry);
        uint8_t *data;
        CHECK(Result_Log(Archive_Read(archive, entry, &data), LOG_LEVEL_ERROR));
        printf("%8zu %s\n", size, name);
        Allocator_Free(&g_HeapAllocator, data, size);
    }
    Archive_Close(archive);
}

TEST(data_mount_takes_the_retail_files)
{
    const char *const dir = M_GetRetailDir();
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    READER reader;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "th095_0102a.ver", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    CHECK(Reader_Size(&reader) > 0);
    Reader_Close(&reader);
    NullHost_CloseFiles();
}
