#include "tests/hdi_builder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/zip_builder.h"
#include "th04/assets/loaders/data.h"

#include "core/base/cp932.h"
#include "core/host/sdl/data.h"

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

TEST(program_banks_keep_different_members_through_folder_zip_and_hdi)
{
    char *const directory = TestDir_Prepare("banks");
    char *const first = TestDir_Join(directory, DATA_OPENING_ARCHIVE);
    char *const second = TestDir_Join(directory, DATA_GAME_ARCHIVE);
    char *const container = TestDir_Join(directory, "data");
    uint8_t opening[84];
    uint8_t game[84];
    M_Archive(opening, "GAMEFT.BFT", "menu");
    M_Archive(game, "GAMEFT.BFT", "play");
    TestDir_Write(first, opening, sizeof(opening));
    TestDir_Write(second, game, sizeof(game));
    char *first_name;
    char *second_name;
    CHECK(Result_Ignore(Cp932_Encode(
        DATA_OPENING_ARCHIVE, strlen(DATA_OPENING_ARCHIVE), &first_name)));
    CHECK(Result_Ignore(Cp932_Encode(
        DATA_GAME_ARCHIVE, strlen(DATA_GAME_ARCHIVE), &second_name)));
    for (size_t layout = 0; layout < 3; layout++) {
        if (layout == 1) {
            const ZIP_BUILDER_ENTRY entries[] = {
                { first_name, opening, sizeof(opening), 0, true },
                { second_name, game, sizeof(game), 0, true },
            };
            const ZIP_BUILDER_ARCHIVE zip = ZipBuilder_Build(entries, 2);
            TestDir_Write(container, zip.data, zip.size);
            Mem_Free(zip.data);
        } else if (layout == 2) {
            char *first_path;
            char *second_path;
            const char *const first_utf8 = "GENSO/" DATA_OPENING_ARCHIVE;
            const char *const second_utf8 = "GENSO/" DATA_GAME_ARCHIVE;
            CHECK(Result_Ignore(
                Cp932_Encode(first_utf8, strlen(first_utf8), &first_path)));
            CHECK(Result_Ignore(
                Cp932_Encode(second_utf8, strlen(second_utf8), &second_path)));
            const HDI_BUILDER_ENTRY entries[] = {
                { "GENSO/", nullptr, 0, false },
                { first_path, opening, sizeof(opening), false },
                { second_path, game, sizeof(game), false },
            };
            const HDI_BUILDER_IMAGE hdi =
                HdiBuilder_Build(512, false, entries, 3);
            TestDir_Write(container, hdi.data, hdi.size);
            Mem_Free(hdi.data);
            Mem_Free(first_path);
            Mem_Free(second_path);
        }
        VFS *const files = Vfs_Create(&g_HeapAllocator);
        CHECK(Result_Ignore(SdlHost_MountData(
            files, layout == 0 ? directory : container, DATA_OPENING_ARCHIVE)));
        CHECK(Result_Ignore(Data_MountArchives(files)));
        M_CheckContent(files, "OP/gameft.bft", "menu");
        M_CheckContent(files, "main/GAMEFT.BFT", "play");
        CHECK(!Vfs_Exists(files, "gameft.bft"));
        Vfs_Destroy(files);
    }
    Mem_Free(first_name);
    Mem_Free(second_name);
    Mem_Free(first);
    Mem_Free(second);
    Mem_Free(container);
    Mem_Free(directory);
}

TEST(missing_or_corrupt_second_bank_never_mounts_the_first)
{
    char *const directory = TestDir_Prepare("atomic");
    char *const first = TestDir_Join(directory, DATA_OPENING_ARCHIVE);
    char *const second = TestDir_Join(directory, DATA_GAME_ARCHIVE);
    uint8_t opening[84];
    M_Archive(opening, "GAMEFT.BFT", "menu");
    TestDir_Write(first, opening, sizeof(opening));
    for (size_t missing = 0; missing < 2; missing++) {
        if (missing == 1) {
            TestDir_Write(second, "bad", 3);
        }
        VFS *const files = Vfs_Create(&g_HeapAllocator);
        CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, false)));
        RESULT result = Data_MountArchives(files);
        CHECK(!IS_OK(result));
        CHECK(strstr(result.message, DATA_GAME_ARCHIVE) != nullptr);
        CHECK(!Result_Ignore(result));
        CHECK(!Vfs_Exists(files, DATA_OPENING_PREFIX "/GAMEFT.BFT"));
        Vfs_Destroy(files);
    }
    Mem_Free(first);
    Mem_Free(second);
    Mem_Free(directory);
}
