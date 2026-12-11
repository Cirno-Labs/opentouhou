#include "tests/test.h"
#include "th08/data.h"

#include "core/archive.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/io/reader.h"
#include "core/vfs.h"
#include "stg/pbgz.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
