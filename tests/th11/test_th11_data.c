#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_data.h"
#include "th11/data.h"

#include "core/archive.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/io/reader.h"
#include "core/vfs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };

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

TEST(the_data_files_are_th11_dat_and_thbgm_dat)
{
    CHECK_EQ_INT(DATA_ARCHIVE_COUNT, 2);
    CHECK_EQ_STR(g_DataArchives[0], "th11.dat");
    CHECK_EQ_STR(g_DataArchives[1], "thbgm.dat");
}

TEST(loads_an_archive_file_by_its_name_and_a_loose_file)
{
    char *const directory = TestDir_Prepare("loads");
    const TH11_DATA_FILE files[] = {
        m_Version,
        { "title00.png", "from-archive" },
    };
    Th11Data_WriteArchive(directory, files, 2);
    Th11Data_WriteFile(directory, "loose.dat", "from-loose", 10);

    CHECK(Result_Log(Th11Data_Mount(directory), LOG_LEVEL_ERROR));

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

    Th11Data_Unmount();
    Mem_Free(directory);
}

TEST(an_archive_file_wins_over_a_loose_file_of_the_same_name)
{
    char *const directory = TestDir_Prepare("archive_wins");
    const TH11_DATA_FILE files[] = {
        m_Version,
        { "same.txt", "archive-version" },
    };
    Th11Data_WriteArchive(directory, files, 2);
    Th11Data_WriteFile(directory, "same.txt", "loose-version", 13);

    CHECK(Result_Log(Th11Data_Mount(directory), LOG_LEVEL_ERROR));
    READER reader;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "same.txt", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "archive-version"));
    Reader_Close(&reader);

    Th11Data_Unmount();
    Mem_Free(directory);
}

TEST(a_missing_archive_fails_naming_it)
{
    char *const directory = TestDir_Prepare("missing_archive");
    const RESULT result = Th11Data_Mount(directory);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "th11.dat") != nullptr);
    Result_Ignore(result);
    Th11Data_Unmount();
    Mem_Free(directory);
}

TEST(an_archive_without_the_version_file_fails_naming_it)
{
    char *const directory = TestDir_Prepare("no_version");
    const TH11_DATA_FILE file = { "th11_0100b.ver", "0100b" };
    Th11Data_WriteArchive(directory, &file, 1);

    const RESULT result = Th11Data_Mount(directory);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "th11_0100a.ver") != nullptr);
    Result_Ignore(result);
    Th11Data_Unmount();
    Mem_Free(directory);
}

static void M_CheckRetailBatch(const int32_t batch)
{
    READER file;
    if (!Result_Log(Th11Data_OpenRetailArchive(&file), LOG_LEVEL_ERROR)) {
        TEST_FAIL("cannot open the retail archive");
        return;
    }
    ARCHIVE *archive;
    if (!Result_Log(
            Archive_Open(&g_DataFormat, &file, &g_HeapAllocator, &archive),
            LOG_LEVEL_ERROR)) {
        TEST_FAIL("cannot parse the retail archive");
        return;
    }
    const int32_t count = Archive_GetCount(archive);
    CHECK(count > 0);
    int32_t decoded = 0;
    for (int32_t i = batch; i < count; i += 8) {
        const ARCHIVE_ENTRY *const entry = Archive_GetEntry(archive, i);
        const char *const name = ArchiveEntry_GetName(entry);
        CHECK(Archive_Find(archive, name) == entry);
        const size_t size = ArchiveEntry_GetSize(entry);
        uint8_t *data;
        if (Result_Log(Archive_Read(archive, entry, &data), LOG_LEVEL_ERROR)) {
            Allocator_Free(&g_HeapAllocator, data, size);
            decoded++;
        } else {
            TEST_FAIL("cannot decode archive entry %d", i);
        }
    }
    printf(
        "decoded %d of %d retail entries in batch %d/8\n", decoded, count,
        batch + 1);
    Archive_Close(archive);
}

TEST(retail_archive_batch_1_decodes)
{
    M_CheckRetailBatch(0);
}

TEST(retail_archive_batch_2_decodes)
{
    M_CheckRetailBatch(1);
}

TEST(retail_archive_batch_3_decodes)
{
    M_CheckRetailBatch(2);
}

TEST(retail_archive_batch_4_decodes)
{
    M_CheckRetailBatch(3);
}

TEST(retail_archive_batch_5_decodes)
{
    M_CheckRetailBatch(4);
}

TEST(retail_archive_batch_6_decodes)
{
    M_CheckRetailBatch(5);
}

TEST(retail_archive_batch_7_decodes)
{
    M_CheckRetailBatch(6);
}

TEST(retail_archive_batch_8_decodes)
{
    M_CheckRetailBatch(7);
}

TEST(data_mount_takes_the_retail_files)
{
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    READER reader;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "th11_0100a.ver", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    CHECK(Reader_Size(&reader) > 0);
    Reader_Close(&reader);
    NullHost_CloseFiles();
}
