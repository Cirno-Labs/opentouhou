#include "tests/test.h"
#include "tests/test_dir.h"
#include "th01/assets/translator/apply.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/image.h"
#include "core/io/writer.h"
#include "core/text/translation.h"
#include "core/vfs/mount.h"
#include "pc98/translator/image.h"

#include <stdio.h>
#include <string.h>

static PROGRAM_ASSETS m_Assets;
static uint8_t m_Pixels[4 * 2];
static VFS *m_Files;
static FILE *m_Log;

static void M_WritePng(const char *const path, const IMAGE *const image)
{
    WRITER writer;
    CHECK(Result_Log(Writer_OpenFile(&writer, path), LOG_LEVEL_ERROR));
    Image_EncodePng(image, &writer);
    CHECK(Result_Log(Writer_Close(&writer), LOG_LEVEL_ERROR));
}

// Writes a PNG of width by height pixels at path: white at column 1 of
// row 1, transparent elsewhere.
static void M_WriteImage(
    const char *const path, const int32_t width, const int32_t height)
{
    IMAGE image = Image_Create(width, height, &g_HeapAllocator);
    memset(image.pixels, 0, (size_t)width * height * 4);
    memset(&image.pixels[(width + 1) * 4], 255, 4);
    M_WritePng(path, &image);
    Image_Free(&image);
}

// Mounts directory as the images of the game's files and starts catching
// the warnings.
static void M_Mount(char *const directory)
{
    m_Files = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Log(
        Vfs_MountDir(m_Files, "images", directory, 0, false), LOG_LEVEL_ERROR));
    Mem_Free(directory);
    m_Log = tmpfile();
    Log_SetFile(m_Log);
}

// Gives the title a 4x2 picture of index 0 whose palette is black and
// white, and mounts a fresh test directory as the images of the game's
// files, holding the image of M_WriteImage of width by height as the image
// of REIIDEN2.GRP unless width is 0.
static void M_Begin(
    const char *const name, const int32_t width, const int32_t height)
{
    memset(&m_Assets, 0, sizeof(m_Assets));
    memset(m_Pixels, 0, sizeof(m_Pixels));
    PI_IMAGE *const title = &m_Assets.title.title;
    title->width = 4;
    title->height = 2;
    title->pixels = m_Pixels;
    title->palette[0] = (GFX_COLOR) { 0, 0, 0, 255 };
    for (int32_t i = 1; i < 16; i++) {
        title->palette[i] = (GFX_COLOR) { 255, 255, 255, 255 };
    }
    char *const directory = TestDir_Prepare(name);
    if (width != 0) {
        char *const path = TestDir_Join(directory, "REIIDEN2.GRP.png");
        M_WriteImage(path, width, height);
        Mem_Free(path);
    }
    M_Mount(directory);
}

static void M_End(void)
{
    Log_SetFile(nullptr);
    fclose(m_Log);
    Vfs_Destroy(m_Files);
}

// Returns the warnings so far, which the caller frees.
static char *M_Warnings(void)
{
    fflush(m_Log);
    const long size = ftell(m_Log);
    rewind(m_Log);
    char *const text = Mem_AllocZ((size_t)size + 1);
    CHECK(fread(text, 1, (size_t)size, m_Log) == (size_t)size);
    // The stream goes on to take writes, and C wants a seek between a read
    // and a write: Windows drops the writes without one.
    fseek(m_Log, 0, SEEK_END);
    return text;
}

static void M_CheckWarned(const char *const part)
{
    char *const warnings = M_Warnings();
    CHECK(strstr(warnings, part) != nullptr);
    Mem_Free(warnings);
}

static void M_Apply(void)
{
    TranslatorImage_Use(m_Files, TRANSLATION_PATH);
    CHECK(Result_Ignore(Translator_Apply(&m_Assets)));
    TranslatorImage_Use(nullptr, nullptr);
}

TEST(an_image_pastes_onto_the_loaded_picture)
{
    M_Begin("paste", 4, 2);
    M_Apply();
    const uint8_t expected[8] = { 0, 0, 0, 0, 0, 1, 0, 0 };
    CHECK(memcmp(m_Pixels, expected, sizeof(expected)) == 0);
    char *const warnings = M_Warnings();
    CHECK_EQ_STR(warnings, "");
    Mem_Free(warnings);
    M_End();
}

TEST(an_image_of_another_size_is_skipped)
{
    M_Begin("size", 2, 2);
    M_Apply();
    M_CheckWarned("images/REIIDEN2.grp.png skipped: it is 2x2");
    const uint8_t expected[8] = {};
    CHECK(memcmp(m_Pixels, expected, sizeof(expected)) == 0);
    M_End();
}

TEST(no_image_changes_nothing)
{
    M_Begin("none", 0, 0);
    M_Apply();
    const uint8_t expected[8] = {};
    CHECK(memcmp(m_Pixels, expected, sizeof(expected)) == 0);
    char *const warnings = M_Warnings();
    CHECK_EQ_STR(warnings, "");
    Mem_Free(warnings);
    M_End();
}

// The HUD's mask takes a PNG like a sprite sheet: magenta clears a pixel,
// white sets one and a transparent one keeps it.
TEST(an_image_repaints_the_hud_mask)
{
    M_Begin("mask", 0, 0);
    M_End();
    uint8_t coverage[GRF_WIDTH * GRF_HEIGHT] = {};
    coverage[0] = 1;
    m_Assets.gameplay.hud.coverage = coverage;
    IMAGE image = Image_Create(GRF_WIDTH, GRF_HEIGHT, &g_HeapAllocator);
    memset(image.pixels, 0, (size_t)GRF_WIDTH * GRF_HEIGHT * 4);
    const uint8_t clear[4] = { 255, 0, 255, 255 };
    memcpy(&image.pixels[0], clear, 4);
    memset(&image.pixels[4], 255, 4);
    char *const directory = TestDir_Prepare("mask");
    char *const path = TestDir_Join(directory, "MASK.GRF.png");
    M_WritePng(path, &image);
    Image_Free(&image);
    Mem_Free(path);
    M_Mount(directory);
    M_Apply();
    CHECK(coverage[0] == 0);
    CHECK(coverage[1] == 1);
    CHECK(coverage[2] == 0);
    M_End();
}
