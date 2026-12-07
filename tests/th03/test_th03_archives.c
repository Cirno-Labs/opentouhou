#include "tests/hdi_builder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/zip_builder.h"
#include "th03/assets/loaders/data.h"

#include "core/host/sdl/data.h"
#include "core/io/file.h"
#include "core/io/writer.h"

static void M_Archive(
    uint8_t bytes[84], const char *const name, const char content[4])
{
    memset(bytes, 0, 84);
    bytes[0] = 64;
    bytes[4] = 1;
    bytes[6] = 0x27;
    bytes[16] = 0x88;
    bytes[17] = 0xf3;
    bytes[18] = 0x93;
    memcpy(bytes + 19, name, strlen(name));
    bytes[32] = bytes[34] = 4;
    bytes[36] = 80;
    uint8_t key = 0x27;
    for (size_t i = 16; i < 80; i++) {
        const uint8_t value = bytes[i];
        bytes[i] ^= key;
        key = (uint8_t)(key - value);
    }
    for (size_t i = 0; i < 4; i++) {
        bytes[80 + i] = (uint8_t)content[i] ^ 0x93;
    }
}

static void M_Content(
    VFS *const files, const char *const path, const char *const expected)
{
    READER reader;
    const bool opened =
        Result_Ignore(Vfs_Open(files, path, VFS_IN_MEMORY, &reader));
    CHECK(opened);
    if (opened) {
        CHECK_EQ_INT(Reader_Size(&reader), 4);
        CHECK_EQ_INT(memcmp(Reader_Borrow(&reader, 4), expected, 4), 0);
        Reader_Close(&reader);
    }
}

TEST(both_archives_resolve_through_folder_zip_and_hdi_mounts)
{
    char *const directory = TestDir_Prepare("layouts");
    char first[1024];
    char second[1024];
    char container[1024];
    snprintf(first, sizeof(first), "%s/%s", directory, DATA_OPENING_ARCHIVE);
    snprintf(second, sizeof(second), "%s/%s", directory, DATA_BATTLE_ARCHIVE);
    snprintf(container, sizeof(container), "%s/data", directory);
    uint8_t opening[84];
    uint8_t battle[84];
    M_Archive(opening, "OP.TXT", "menu");
    M_Archive(battle, "MAIN.TXT", "play");
    TestDir_Write(first, opening, sizeof(opening));
    TestDir_Write(second, battle, sizeof(battle));
    for (size_t layout = 0; layout < 3; layout++) {
        if (layout == 1) {
            const ZIP_BUILDER_ENTRY entries[] = {
                {
                    "\x96\xb2\x8e\x9e\x8b\xf3"
                    "1.DAT",
                    opening,
                    sizeof(opening),
                    0,
                    true,
                },
                {
                    "\x96\xb2\x8e\x9e\x8b\xf3"
                    "2.DAT",
                    battle,
                    sizeof(battle),
                    0,
                    true,
                },
            };
            const ZIP_BUILDER_ARCHIVE zip = ZipBuilder_Build(entries, 2);
            TestDir_Write(container, zip.data, zip.size);
            Mem_Free(zip.data);
        } else if (layout == 2) {
            const HDI_BUILDER_ENTRY entries[] = {
                { "YUMEZIKU/", nullptr, 0, false },
                {
                    "YUMEZIKU/\x96\xb2\x8e\x9e\x8b\xf3"
                    "1.DAT",
                    opening,
                    sizeof(opening),
                    false,
                },
                {
                    "YUMEZIKU/\x96\xb2\x8e\x9e\x8b\xf3"
                    "2.DAT",
                    battle,
                    sizeof(battle),
                    false,
                },
            };
            const HDI_BUILDER_IMAGE hdi =
                HdiBuilder_Build(512, false, entries, 3);
            TestDir_Write(container, hdi.data, hdi.size);
            Mem_Free(hdi.data);
        }
        VFS *const files = Vfs_Create(&g_HeapAllocator);
        CHECK(Result_Ignore(SdlHost_MountData(
            files, layout == 0 ? directory : container, DATA_OPENING_ARCHIVE)));
        const bool mounted =
            Result_Log(Data_MountArchives(files), LOG_LEVEL_ERROR);
        if (!mounted) {
            TEST_FAIL("archive layout %zu failed", layout);
        }
        M_Content(files, "op.txt", "menu");
        M_Content(files, "main.txt", "play");
        Vfs_Destroy(files);
    }
    Mem_Free(directory);
}

TEST(a_bad_second_archive_does_not_partially_mount_the_first)
{
    char *const directory = TestDir_Prepare("partial_mount");
    char path[1024];
    uint8_t opening[84];
    M_Archive(opening, "OP.TXT", "menu");
    snprintf(path, sizeof(path), "%s/%s", directory, DATA_OPENING_ARCHIVE);
    TestDir_Write(path, opening, sizeof(opening));
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, true)));
    RESULT result = Data_MountArchives(files);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, DATA_BATTLE_ARCHIVE) != nullptr);
    CHECK(!Result_Ignore(result));
    READER reader;
    CHECK(!Result_Ignore(Vfs_Open(files, "op.txt", VFS_IN_MEMORY, &reader)));
    snprintf(path, sizeof(path), "%s/%s", directory, DATA_BATTLE_ARCHIVE);
    TestDir_Write(path, "bad", 3);
    result = Data_MountArchives(files);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, DATA_BATTLE_ARCHIVE) != nullptr);
    CHECK(!Result_Ignore(result));
    CHECK(!Result_Ignore(Vfs_Open(files, "op.txt", VFS_IN_MEMORY, &reader)));
    Vfs_Destroy(files);
    Mem_Free(directory);
}
