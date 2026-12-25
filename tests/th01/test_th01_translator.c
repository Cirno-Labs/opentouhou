#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/test_strings.h"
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

// Writes a 2x1 PNG, a white pixel then a transparent one, at path.
static void M_WriteImage(const char *const path)
{
    IMAGE image = Image_Create(2, 1, &g_HeapAllocator);
    memset(image.pixels, 255, 4);
    WRITER writer;
    CHECK(Result_Log(Writer_OpenFile(&writer, path), LOG_LEVEL_ERROR));
    Image_EncodePng(&image, &writer);
    CHECK(Result_Log(Writer_Close(&writer), LOG_LEVEL_ERROR));
    Image_Free(&image);
}

// Gives the title a 4x2 picture of index 0 whose palette is black and
// white, and mounts a fresh test directory as the game's files, holding
// the image of M_WriteImage as image_name unless that is nullptr.
static void M_Begin(const char *const name, const char *const image_name)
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
    if (image_name != nullptr) {
        char *const path = TestDir_Join(directory, image_name);
        M_WriteImage(path);
        Mem_Free(path);
    }
    m_Files = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Log(
        Vfs_MountDir(m_Files, "", directory, 0, false), LOG_LEVEL_ERROR));
    Mem_Free(directory);
    m_Log = tmpfile();
    Log_SetFile(m_Log);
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

static void M_Apply(const char *const path, const char *const text)
{
    TRANSLATION *const translation = TestStrings_ReadFile(path, text);
    TranslatorImage_Use(translation, m_Files);
    CHECK(Result_Ignore(Translator_Apply(&m_Assets)));
    TranslatorImage_Use(nullptr, nullptr);
    Translation_WarnUnused(translation);
    Translation_Free(translation);
}

TEST(an_image_edit_pastes_onto_the_loaded_picture)
{
    M_Begin("paste", "title_en.png");
    M_Apply(
        "images.toml",
        "'reiiden2.GRP' = [{path = 'title_en.png', x = 1, y = 1}]\n");
    const uint8_t expected[8] = { 0, 0, 0, 0, 0, 1, 0, 0 };
    CHECK(memcmp(m_Pixels, expected, sizeof(expected)) == 0);
    char *const warnings = M_Warnings();
    CHECK_EQ_STR(warnings, "");
    Mem_Free(warnings);
    M_End();
}

TEST(an_unknown_file_is_warned_about)
{
    M_Begin("unknown", "x.png");
    M_Apply("images.toml", "'NOPE.GRP' = [{path = 'x.png'}]\n");
    M_CheckWarned("line 1: NOPE.GRP skipped: the game translates no data");
    const uint8_t expected[8] = {};
    CHECK(memcmp(m_Pixels, expected, sizeof(expected)) == 0);
    M_End();
}

TEST(a_missing_image_is_skipped)
{
    M_Begin("missing", nullptr);
    M_Apply("images.toml", "'REIIDEN2.GRP' = [{path = 'gone.png'}]\n");
    M_CheckWarned("line 1: image gone.png skipped: no such image file");
    const uint8_t expected[8] = {};
    CHECK(memcmp(m_Pixels, expected, sizeof(expected)) == 0);
    M_End();
}

TEST(no_translation_changes_nothing)
{
    M_Begin("none", nullptr);
    CHECK(Result_Ignore(Translator_Apply(&m_Assets)));
    const uint8_t expected[8] = {};
    CHECK(memcmp(m_Pixels, expected, sizeof(expected)) == 0);
    M_End();
}
