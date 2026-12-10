#include "tests/hdi_builder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/zip_builder.h"
#include "th05/assets/loaders/data.h"

#include "core/base/cp932.h"
#include "core/host/sdl/data.h"

#define M_BANK_COUNT 3

static const char *const m_Archives[M_BANK_COUNT] = {
    DATA_OPENING_ARCHIVE,
    DATA_GAME_ARCHIVE,
    DATA_MUSIC_ARCHIVE,
};

static const char *const m_Contents[M_BANK_COUNT] = { "menu", "play", "song" };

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

static void M_CheckContent(
    VFS *const files, const char *const path, const char content[4])
{
    READER reader;
    const bool opened =
        Result_Ignore(Vfs_Open(files, path, VFS_IN_MEMORY, &reader));
    CHECK(opened);
    if (opened) {
        CHECK_EQ_INT(Reader_Size(&reader), 4);
        CHECK_EQ_INT(memcmp(Reader_Borrow(&reader, 4), content, 4), 0);
        Reader_Close(&reader);
    }
}

static void M_WriteZip(
    const char *const container, char *const names[M_BANK_COUNT],
    uint8_t archives[M_BANK_COUNT][84])
{
    ZIP_BUILDER_ENTRY entries[M_BANK_COUNT] = {};
    for (size_t i = 0; i < M_BANK_COUNT; i++) {
        entries[i] = (ZIP_BUILDER_ENTRY) { names[i], archives[i], 84, 0, true };
    }
    const ZIP_BUILDER_ARCHIVE zip = ZipBuilder_Build(entries, M_BANK_COUNT);
    TestDir_Write(container, zip.data, zip.size);
    Mem_Free(zip.data);
}

static void M_WriteHdi(
    const char *const container, uint8_t archives[M_BANK_COUNT][84])
{
    char *paths[M_BANK_COUNT] = {};
    HDI_BUILDER_ENTRY entries[M_BANK_COUNT + 1] = {
        { "KAIKI/", nullptr, 0, false },
    };
    for (size_t i = 0; i < M_BANK_COUNT; i++) {
        char utf8[64] = "KAIKI/";
        strcat(utf8, m_Archives[i]);
        CHECK(Result_Ignore(Cp932_Encode(utf8, strlen(utf8), &paths[i])));
        entries[i + 1] =
            (HDI_BUILDER_ENTRY) { paths[i], archives[i], 84, false };
    }
    const HDI_BUILDER_IMAGE hdi =
        HdiBuilder_Build(512, false, entries, M_BANK_COUNT + 1);
    TestDir_Write(container, hdi.data, hdi.size);
    Mem_Free(hdi.data);
    for (size_t i = 0; i < M_BANK_COUNT; i++) {
        Mem_Free(paths[i]);
    }
}

TEST(program_banks_keep_different_members_through_folder_zip_and_hdi)
{
    char *const directory = TestDir_Prepare("banks");
    char *const container = TestDir_Join(directory, "data");
    uint8_t archives[M_BANK_COUNT][84];
    char *names[M_BANK_COUNT] = {};
    for (size_t i = 0; i < M_BANK_COUNT; i++) {
        M_Archive(archives[i], "GAMEFT.BFT", m_Contents[i]);
        char *const path = TestDir_Join(directory, m_Archives[i]);
        TestDir_Write(path, archives[i], sizeof(archives[i]));
        Mem_Free(path);
        const size_t length = strlen(m_Archives[i]);
        CHECK(Result_Ignore(Cp932_Encode(m_Archives[i], length, &names[i])));
    }
    for (size_t layout = 0; layout < 3; layout++) {
        if (layout == 1) {
            M_WriteZip(container, names, archives);
        } else if (layout == 2) {
            M_WriteHdi(container, archives);
        }
        VFS *const files = Vfs_Create(&g_HeapAllocator);
        const char *const root = layout == 0 ? directory : container;
        CHECK(Result_Ignore(
            SdlHost_MountData(files, root, DATA_OPENING_ARCHIVE)));
        CHECK(Result_Ignore(Data_MountArchives(files)));
        M_CheckContent(files, "OP/gameft.bft", "menu");
        M_CheckContent(files, "main/GAMEFT.BFT", "play");
        M_CheckContent(files, "Music/GameFT.bft", "song");
        CHECK(!Vfs_Exists(files, "gameft.bft"));
        Vfs_Destroy(files);
    }
    for (size_t i = 0; i < M_BANK_COUNT; i++) {
        Mem_Free(names[i]);
    }
    Mem_Free(container);
    Mem_Free(directory);
}

TEST(missing_or_corrupt_later_bank_never_mounts_the_earlier_ones)
{
    uint8_t archive[84];
    M_Archive(archive, "GAMEFT.BFT", "menu");
    for (size_t bad = 1; bad < M_BANK_COUNT; bad++) {
        for (size_t corrupt = 0; corrupt < 2; corrupt++) {
            char name[16] = {};
            snprintf(name, sizeof(name), "atomic%zu%zu", bad, corrupt);
            char *const directory = TestDir_Prepare(name);
            for (size_t i = 0; i <= bad; i++) {
                char *const path = TestDir_Join(directory, m_Archives[i]);
                if (i < bad) {
                    TestDir_Write(path, archive, sizeof(archive));
                } else if (corrupt == 1) {
                    TestDir_Write(path, "bad", 3);
                }
                Mem_Free(path);
            }
            VFS *const files = Vfs_Create(&g_HeapAllocator);
            CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, false)));
            const RESULT result = Data_MountArchives(files);
            CHECK(!IS_OK(result));
            CHECK(strstr(result.message, m_Archives[bad]) != nullptr);
            CHECK(!Result_Ignore(result));
            CHECK(!Vfs_Exists(files, DATA_OPENING_PREFIX "/GAMEFT.BFT"));
            CHECK(!Vfs_Exists(files, DATA_GAME_PREFIX "/GAMEFT.BFT"));
            Vfs_Destroy(files);
            Mem_Free(directory);
        }
    }
}
