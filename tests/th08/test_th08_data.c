#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th08/th08_data.h"
#include "th08/data.h"

#include "core/archive.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/io/reader.h"
#include "core/patch.h"
#include "core/vfs.h"
#include "stg/pbgz.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const TH08_DATA_FILE m_Version = { "th08_0100d.ver", "0100d" };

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

// Returns the folder of the retail data that $TH08_DATA names, or skips
// the test when it is unset.
static const char *M_GetRetailDir(void)
{
    const char *const dir = getenv("TH08_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH08_DATA names no folder of th08 1.00d");
    }
    return dir;
}

TEST(the_data_files_are_th08_dat_and_thbgm_dat)
{
    CHECK_EQ_INT(DATA_ARCHIVE_COUNT, 2);
    CHECK_EQ_STR(g_DataArchives[0], "th08.dat");
    CHECK_EQ_STR(g_DataArchives[1], "thbgm.dat");
}

TEST(loads_an_archive_file_by_its_name_and_a_loose_file)
{
    char *const directory = TestDir_Prepare("loads");
    const TH08_DATA_FILE files[] = {
        m_Version,
        { "text.anm", "from-archive" },
    };
    Th08Data_WriteArchive(directory, files, 2);
    Th08Data_WriteMusic(directory, nullptr, 0);
    Th08Data_WriteFile(directory, "loose.dat", "from-loose", 10);

    CHECK(Result_Log(Th08Data_Mount(directory), LOG_LEVEL_ERROR));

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

    Th08Data_Unmount();
    Mem_Free(directory);
}

TEST(an_archive_file_wins_over_a_loose_file_of_the_same_name)
{
    char *const directory = TestDir_Prepare("archive_wins");
    const TH08_DATA_FILE files[] = {
        m_Version,
        { "same.txt", "archive-version" },
    };
    Th08Data_WriteArchive(directory, files, 2);
    Th08Data_WriteMusic(directory, nullptr, 0);
    Th08Data_WriteFile(directory, "same.txt", "loose-version", 13);

    CHECK(Result_Log(Th08Data_Mount(directory), LOG_LEVEL_ERROR));
    READER reader;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "same.txt", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "archive-version"));
    Reader_Close(&reader);

    Th08Data_Unmount();
    Mem_Free(directory);
}

TEST(a_missing_archive_fails_naming_it)
{
    char *const directory = TestDir_Prepare("missing_archive");
    const RESULT result = Th08Data_Mount(directory);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "th08.dat") != nullptr);
    Result_Ignore(result);
    Th08Data_Unmount();
    Mem_Free(directory);
}

TEST(an_archive_without_the_version_file_fails_naming_it)
{
    char *const directory = TestDir_Prepare("no_version");
    const TH08_DATA_FILE file = { "th08_0100c.ver", "0100c" };
    Th08Data_WriteArchive(directory, &file, 1);

    const RESULT result = Th08Data_Mount(directory);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "th08_0100d.ver") != nullptr);
    Result_Ignore(result);
    Th08Data_Unmount();
    Mem_Free(directory);
}

TEST(a_missing_thbgm_dat_fails_naming_it)
{
    char *const directory = TestDir_Prepare("no_music");
    Th08Data_WriteArchive(directory, &m_Version, 1);
    const RESULT result = Th08Data_Mount(directory);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "thbgm.dat") != nullptr);
    Result_Ignore(result);
    Th08Data_Unmount();
    Mem_Free(directory);
}

TEST(a_thbgm_dat_of_another_version_fails)
{
    char *const directory = TestDir_Prepare("other_music");
    Th08Data_WriteArchive(directory, &m_Version, 1);
    const uint8_t headers[][16] = {
        { 'Z', 'W', 'A', 'V', 2, 0, 0, 0, 0, 8, 0, 0 },
        { 'Z', 'W', 'A', 'V', 1, 0, 0, 0, 0, 7, 0, 0 },
        { 'Z', 'W', 'A', 'X', 1, 0, 0, 0, 0, 8, 0, 0 },
    };
    for (size_t i = 0; i < ARRAY_SIZE(headers); i++) {
        Th08Data_WriteFile(directory, "thbgm.dat", headers[i], 16);
        const RESULT result = Th08Data_Mount(directory);
        CHECK(!IS_OK(result));
        CHECK(strstr(result.message, "thbgm.dat") != nullptr);
        Result_Ignore(result);
        Th08Data_Unmount();
    }
    Th08Data_WriteFile(directory, "thbgm.dat", "ZWAV", 4);
    CHECK(!Result_Ignore(Th08Data_Mount(directory)));
    Th08Data_Unmount();
    Mem_Free(directory);
}

TEST(files_are_classified_by_their_name)
{
    static const char *const gameplay[] = {
        "data/ecldata1.ecl", "data/stage7.std", "data/ply00a.sht",
        "data/msg8.dat",     "ecldata1.ecl",
    };
    for (size_t i = 0; i < ARRAY_SIZE(gameplay); i++) {
        CHECK_EQ_INT(g_PatchGame.classify(gameplay[i]), PATCH_FILE_GAMEPLAY);
    }
    static const char *const data[] = {
        "data/front.anm",      "data/text.anm",    "data/title01.anm",
        "data/result00.anm",   "data/music00.anm", "data/staff01.anm",
        "data/th08_0100d.ver",
    };
    for (size_t i = 0; i < ARRAY_SIZE(data); i++) {
        CHECK_EQ_INT(g_PatchGame.classify(data[i]), PATCH_FILE_DATA);
    }
    static const char *const ignored[] = {
        "data/eff01.anm",
        "data/etama.anm",
        "data/stg1enm.anm",
    };
    for (size_t i = 0; i < ARRAY_SIZE(ignored); i++) {
        CHECK_EQ_INT(g_PatchGame.classify(ignored[i]), PATCH_FILE_IGNORED);
    }
}

TEST(the_patch_game_is_v1_00d_with_paths)
{
    CHECK_EQ_STR(g_PatchGame.build, "v1.00d");
    CHECK_EQ_INT(g_PatchGame.layout, PATCH_LAYOUT_PATHS);
}

TEST(every_entry_of_the_retail_archive_decodes)
{
    const char *const dir = M_GetRetailDir();
    char path[1024];
    snprintf(path, sizeof(path), "%s/th08.dat", dir);
    READER file;
    CHECK(Result_Log(Reader_OpenFile(&file, path), LOG_LEVEL_ERROR));
    ARCHIVE *archive;
    CHECK(Result_Log(
        Archive_Open(&g_PbgzFormat, &file, &g_HeapAllocator, &archive),
        LOG_LEVEL_ERROR));
    const int32_t count = Archive_GetCount(archive);
    CHECK(count > 0);
    int32_t encrypted = 0;
    for (int32_t i = 0; i < count; i++) {
        const ARCHIVE_ENTRY *const entry = Archive_GetEntry(archive, i);
        const size_t size = ArchiveEntry_GetSize(entry);
        uint8_t *data;
        CHECK(Result_Log(Archive_Read(archive, entry, &data), LOG_LEVEL_ERROR));
        if (size >= 3 && memcmp(data, "edz", 3) == 0) {
            printf("still encrypted: %s\n", ArchiveEntry_GetName(entry));
            encrypted++;
        }
        printf("%8zu %s\n", size, ArchiveEntry_GetName(entry));
        Allocator_Free(&g_HeapAllocator, data, size);
    }
    CHECK_EQ_INT(encrypted, 0);
    Archive_Close(archive);
}

TEST(data_mount_takes_the_retail_files)
{
    const char *const dir = M_GetRetailDir();
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    READER reader;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "data/text.anm", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    CHECK(Reader_Size(&reader) > 0);
    Reader_Close(&reader);
    NullHost_CloseFiles();
}
