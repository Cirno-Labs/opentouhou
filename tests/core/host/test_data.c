#include "tests/hdi_builder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/zip_builder.h"

#include "core/archive/formats/zip.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/host/sdl/data.h"
#include "core/io/reader.h"
#include "core/vfs.h"

#include <string.h>

static void M_CheckRoot(
    const ZIP_BUILDER_ENTRY *const entries, const int count,
    const char *const expected)
{
    ZIP_BUILDER_ARCHIVE data = ZipBuilder_Build(entries, count);
    READER reader;
    Reader_OpenBuffer(&reader, data.data, data.size, nullptr);
    ARCHIVE *archive;
    CHECK(Result_Log(
        Archive_Open(&g_ZipFormat, &reader, &g_HeapAllocator, &archive),
        LOG_LEVEL_ERROR));
    char *const root = SdlHost_FindDataRoot(archive);
    CHECK_EQ_STR(root, expected);
    Mem_Free(root);
    Archive_Close(archive);
    Mem_Free(data.data);
}

TEST(the_root_is_the_one_top_folder_of_every_file)
{
    const ZIP_BUILDER_ENTRY entries[] = {
        { "東方紅魔郷/", "", 0, 0, false },
        { "東方紅魔郷/th06.exe", "a", 1, 0, false },
        { "東方紅魔郷/data/th06e.dat", "b", 1, 0, false },
    };
    M_CheckRoot(entries, 3, "東方紅魔郷/");
}

TEST(the_root_is_empty_with_a_file_at_the_top)
{
    const ZIP_BUILDER_ENTRY entries[] = {
        { "game/th06.exe", "a", 1, 0, false },
        { "th06e.dat", "b", 1, 0, false },
    };
    M_CheckRoot(entries, 2, "");
}

TEST(the_root_is_empty_with_two_top_folders)
{
    const ZIP_BUILDER_ENTRY entries[] = {
        { "game/th06.exe", "a", 1, 0, false },
        { "gamex/th06e.dat", "b", 1, 0, false },
        { "other/", "", 0, 0, false },
    };
    M_CheckRoot(entries, 3, "");
}

static const HDI_BUILDER_ENTRY m_ImageEntries[] = {
    { "OTHER/", "", 0, false },
    { "OTHER/NOTE.TXT", "n", 1, false },
    { "GAME/", "", 0, false },
    { "GAME/TOUHOU.DAT", "dat", 3, false },
};

static HDI_BUILDER_IMAGE M_BuildImage(void)
{
    return HdiBuilder_Build(
        512, false, m_ImageEntries,
        (int)(sizeof(m_ImageEntries) / sizeof(m_ImageEntries[0])));
}

static void M_CheckMountedAt(
    const char *const path, const char *const marker, const char *const dat)
{
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Log(SdlHost_MountData(files, path, marker), LOG_LEVEL_ERROR));
    READER reader;
    CHECK(Result_Log(
        Vfs_Open(files, "TOUHOU.DAT", VFS_STREAM, &reader), LOG_LEVEL_ERROR));
    char text[4] = "";
    Reader_ReadBytes(&reader, text, 3);
    CHECK(Result_Ignore(Reader_Result(&reader)));
    CHECK_EQ_STR(text, dat);
    Reader_Close(&reader);
    Vfs_Destroy(files);
}

static void M_CheckMounted(const char *const path)
{
    M_CheckMountedAt(path, "TOUHOU.DAT", "dat");
}

TEST(an_image_mounts_below_the_folder_of_the_marker)
{
    char *const directory = TestDir_Prepare("bare_image");
    char *const path = TestDir_Join(directory, "game.zip");
    HDI_BUILDER_IMAGE image = M_BuildImage();
    TestDir_Write(path, image.data, image.size);
    M_CheckMounted(path);
    Mem_Free(image.data);
    Mem_Free(path);
    Mem_Free(directory);
}

// Two games that both ship TOUHOU.DAT, as on a disk with th01 and th02: the
// marker is the second game's own archive 東方封魔.録, in Shift-JIS on disk.
static const HDI_BUILDER_ENTRY m_TwoGameEntries[] = {
    { "TH01/", "", 0, false },
    { "TH01/TOUHOU.DAT", "one", 3, false },
    { "TH02/", "", 0, false },
    { "TH02/TOUHOU.DAT", "two", 3, false },
    { "TH02/\x93\x8c\x95\xfb\x95\x95\x96\x82.\x98\x5e", "pf", 2, false },
};

TEST(an_image_mounts_below_a_marker_with_a_shift_jis_name)
{
    char *const directory = TestDir_Prepare("two_game_image");
    char *const path = TestDir_Join(directory, "games.hdi");
    HDI_BUILDER_IMAGE image = HdiBuilder_Build(
        512, false, m_TwoGameEntries,
        (int)(sizeof(m_TwoGameEntries) / sizeof(m_TwoGameEntries[0])));
    TestDir_Write(path, image.data, image.size);
    M_CheckMountedAt(path, "東方封魔.録", "two");
    M_CheckMountedAt(path, "TOUHOU.DAT", "one");
    Mem_Free(image.data);
    Mem_Free(path);
    Mem_Free(directory);
}

TEST(a_zip_that_holds_one_image_mounts_the_image)
{
    char *const directory = TestDir_Prepare("held_image");
    char *const path = TestDir_Join(directory, "game.zip");
    HDI_BUILDER_IMAGE image = M_BuildImage();
    const ZIP_BUILDER_ENTRY entries[] = {
        { "ReadMe.txt", "r", 1, 0, false },
        { "Game Files/", "", 0, 0, false },
        { "Game Files/Touhou.HDI", image.data, image.size, 0, true },
    };
    ZIP_BUILDER_ARCHIVE zip = ZipBuilder_Build(entries, 3);
    TestDir_Write(path, zip.data, zip.size);
    M_CheckMounted(path);
    Mem_Free(zip.data);
    Mem_Free(image.data);
    Mem_Free(path);
    Mem_Free(directory);
}

TEST(a_zip_that_holds_two_images_fails)
{
    char *const directory = TestDir_Prepare("two_images");
    char *const path = TestDir_Join(directory, "game.zip");
    const ZIP_BUILDER_ENTRY entries[] = {
        { "a.hdi", "a", 1, 0, false },
        { "b/b.hdi", "b", 1, 0, false },
    };
    ZIP_BUILDER_ARCHIVE zip = ZipBuilder_Build(entries, 2);
    TestDir_Write(path, zip.data, zip.size);
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    const RESULT result = SdlHost_MountData(files, path, "TOUHOU.DAT");
    CHECK(!IS_OK(result));
    CHECK(
        strstr(result.message, "holds more than one .hdi: a.hdi and b/b.hdi")
        != nullptr);
    Result_Ignore(result);
    Vfs_Destroy(files);
    Mem_Free(zip.data);
    Mem_Free(path);
    Mem_Free(directory);
}

static void M_WriteImage(
    const char *const directory, const char *const name,
    const HDI_BUILDER_ENTRY *const entries, const int count)
{
    char *const path = TestDir_Join(directory, name);
    HDI_BUILDER_IMAGE image = HdiBuilder_Build(512, false, entries, count);
    TestDir_Write(path, image.data, image.size);
    Mem_Free(image.data);
    Mem_Free(path);
}

static void M_WriteTwoGameImage(
    const char *const directory, const char *const name)
{
    const int count =
        (int)(sizeof(m_TwoGameEntries) / sizeof(m_TwoGameEntries[0]));
    M_WriteImage(directory, name, m_TwoGameEntries, count);
}

// Writes the program's own release zip, which lacks the game's files.
static void M_WriteReleaseZip(const char *const directory)
{
    char *const path = TestDir_Join(directory, "oth02-linux.zip");
    const ZIP_BUILDER_ENTRY entries[] = {
        { "oth02/oth02", "elf", 3, 0, false },
        { "oth02/oth02_readme.txt", "r", 1, 0, false },
    };
    ZIP_BUILDER_ARCHIVE zip = ZipBuilder_Build(entries, 2);
    TestDir_Write(path, zip.data, zip.size);
    Mem_Free(zip.data);
    Mem_Free(path);
}

TEST(the_one_image_beside_the_program_with_the_marker_is_found)
{
    char *const directory = TestDir_Prepare("beside_one");
    M_WriteTwoGameImage(directory, "PC98.HDI");
    M_WriteReleaseZip(directory);
    char *const notes = TestDir_Join(directory, "notes.txt");
    TestDir_Write(notes, "n", 1);
    char *found;
    CHECK(Result_Log(
        SdlHost_FindDataBeside(directory, "東方封魔.録", &found),
        LOG_LEVEL_ERROR));
    CHECK(found != nullptr && Str_EndsWith(found, "PC98.HDI"));
    Mem_Free(found);
    Mem_Free(notes);
    Mem_Free(directory);
}

TEST(files_without_the_marker_beside_the_program_are_ignored)
{
    char *const directory = TestDir_Prepare("beside_none");
    const int count = (int)(sizeof(m_ImageEntries) / sizeof(m_ImageEntries[0]));
    M_WriteImage(directory, "th01.hdi", m_ImageEntries, count);
    M_WriteReleaseZip(directory);
    char *found;
    CHECK(Result_Log(
        SdlHost_FindDataBeside(directory, "東方封魔.録", &found),
        LOG_LEVEL_ERROR));
    CHECK(found == nullptr);
    Mem_Free(directory);
}

TEST(two_files_beside_the_program_with_the_marker_fail)
{
    char *const directory = TestDir_Prepare("beside_two");
    M_WriteTwoGameImage(directory, "a.hdi");
    M_WriteTwoGameImage(directory, "b.Zip");
    char *found;
    const RESULT result =
        SdlHost_FindDataBeside(directory, "東方封魔.録", &found);
    CHECK(!IS_OK(result));
    CHECK(found == nullptr);
    CHECK(strstr(result.message, "a.hdi, b.Zip") != nullptr);
    CHECK(strstr(result.message, "--data") != nullptr);
    Result_Ignore(result);
    Mem_Free(directory);
}
