#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/test_image_edit.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/io/writer.h"
#include "core/text/translation.h"
#include "core/vfs/mount.h"
#include "pc98/translator/image.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    int32_t count;
    int32_t width;
    int32_t height;
    uint8_t first[4];
} PASTES;

static uint8_t m_Pixels[] = {
    255, 255, 255, 255, // white
    255, 0,   255, 255, // magenta
};

static const IMAGE m_Image = { .width = 2, .height = 1, .pixels = m_Pixels };

static void M_Paste(void *const target, const IMAGE *const source)
{
    PASTES *const pastes = target;
    pastes->count++;
    pastes->width = source->width;
    pastes->height = source->height;
    memcpy(pastes->first, source->pixels, sizeof(pastes->first));
}

// Returns what was logged to log, which the caller frees.
static char *M_Logged(FILE *const log)
{
    fflush(log);
    const long size = ftell(log);
    rewind(log);
    char *const text = Mem_AllocZ((size_t)size + 1);
    CHECK(fread(text, 1, (size_t)size, log) == (size_t)size);
    // The stream goes on to take writes, and C wants a seek between a read
    // and a write: Windows drops the writes without one.
    fseek(log, 0, SEEK_END);
    return text;
}

TEST(load_pastes_the_image_of_the_path)
{
    VFS *const files = TestImageEdit_Begin("path", "A.PI", &m_Image);
    TranslatorImage_Use(files, TRANSLATION_PATH);
    PASTES pastes = {};
    TranslatorImage_Load("a.pi", 2, 1, true, M_Paste, &pastes);
    TranslatorImage_Load("B.PI", 2, 1, true, M_Paste, &pastes);
    TranslatorImage_Use(nullptr, nullptr);
    TestImageEdit_End(files);
    CHECK_EQ_INT(pastes.count, 1);
    CHECK_EQ_INT(pastes.width, 2);
    CHECK_EQ_INT(pastes.height, 1);
    CHECK(memcmp(pastes.first, m_Pixels, 4) == 0);
}

// Writes image as a PNG to the file name of directory.
static void M_WritePng(
    const char *const directory, const char *const name,
    const IMAGE *const image)
{
    char *const path = TestDir_Join(directory, name);
    WRITER writer;
    CHECK(Result_Log(Writer_OpenFile(&writer, path), LOG_LEVEL_ERROR));
    Image_EncodePng(image, &writer);
    CHECK(Result_Log(Writer_Close(&writer), LOG_LEVEL_ERROR));
    Mem_Free(path);
}

// Mounts directory at mount in files, at priority.
static void M_MountAt(
    VFS *const files, const char *const directory, const char *const mount,
    const int32_t priority)
{
    CHECK(Result_Log(
        Vfs_MountDir(files, mount, directory, priority, false),
        LOG_LEVEL_ERROR));
}

// Returns files with directory mounted at mount.
static VFS *M_MountDir(const char *const directory, const char *const mount)
{
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    M_MountAt(files, directory, mount, 0);
    return files;
}

// Returns files with a test directory mounted at mount, holding the file
// A.PI.png: image as a PNG, or the text bytes when image is nullptr.
static VFS *M_Mount(
    const char *const name, const char *const mount, const IMAGE *const image,
    const char *const bytes)
{
    char *const directory = TestDir_Prepare(name);
    if (image != nullptr) {
        M_WritePng(directory, "A.PI.png", image);
    } else {
        char *const path = TestDir_Join(directory, "A.PI.png");
        TestDir_Write(path, bytes, strlen(bytes));
        Mem_Free(path);
    }
    VFS *const files = M_MountDir(directory, mount);
    Mem_Free(directory);
    return files;
}

TEST(load_reads_the_images_folder_of_the_translation)
{
    VFS *const files = M_Mount("folder", "lang/images", &m_Image, nullptr);
    TranslatorImage_Use(files, "lang");
    PASTES pastes = {};
    TranslatorImage_Load("A.PI", 2, 1, true, M_Paste, &pastes);
    TranslatorImage_Use(nullptr, nullptr);
    Vfs_Destroy(files);
    CHECK_EQ_INT(pastes.count, 1);
}

// The first pixel of each image that a load pasted, in order.
typedef struct {
    int32_t count;
    uint8_t firsts[2][4];
} LAYERS;

// Records the first pixel of each image pasted onto target.
static void M_PasteLayer(void *const target, const IMAGE *const source)
{
    LAYERS *const layers = target;
    CHECK(layers->count < 2);
    memcpy(layers->firsts[layers->count++], source->pixels, 4);
}

TEST(load_pastes_each_patch_from_the_lowest_up)
{
    uint8_t black[] = { 0, 0, 0, 255, 0, 0, 0, 255 };
    const IMAGE plate = { .width = 2, .height = 1, .pixels = black };
    char *const below = TestDir_Prepare("layers_below");
    char *const above = TestDir_Prepare("layers_above");
    M_WritePng(below, "A.PI.png", &plate);
    M_WritePng(above, "A.PI.png", &m_Image);
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    // Mounted high first, so that the order comes from the priorities.
    M_MountAt(files, above, "images", 1);
    M_MountAt(files, below, "images", 0);
    Mem_Free(below);
    Mem_Free(above);
    TranslatorImage_Use(files, TRANSLATION_PATH);
    LAYERS layers = {};
    TranslatorImage_Load("A.PI", 2, 1, true, M_PasteLayer, &layers);
    TranslatorImage_Use(nullptr, nullptr);
    Vfs_Destroy(files);
    CHECK_EQ_INT(layers.count, 2);
    CHECK(memcmp(layers.firsts[0], black, 4) == 0);
    CHECK(memcmp(layers.firsts[1], m_Pixels, 4) == 0);
}

TEST(load_skips_a_png_that_cannot_be_decoded_with_a_warning)
{
    VFS *const files = M_Mount("garbage", "images", nullptr, "not a png");
    TranslatorImage_Use(files, TRANSLATION_PATH);
    FILE *const log = tmpfile();
    Log_SetFile(log);
    PASTES pastes = {};
    TranslatorImage_Load("A.PI", 2, 1, true, M_Paste, &pastes);
    Log_SetFile(nullptr);
    TranslatorImage_Use(nullptr, nullptr);
    Vfs_Destroy(files);
    CHECK_EQ_INT(pastes.count, 0);
    char *const logged = M_Logged(log);
    CHECK(strstr(logged, "skipped: the file cannot be decoded") != nullptr);
    Mem_Free(logged);
    fclose(log);
}

TEST(load_pastes_nothing_without_files)
{
    PASTES pastes = {};
    TranslatorImage_Load("A.PI", 2, 1, true, M_Paste, &pastes);
    CHECK_EQ_INT(pastes.count, 0);
}

TEST(load_skips_an_image_of_another_size_with_a_warning)
{
    VFS *const files = TestImageEdit_Begin("size", "A.PI", &m_Image);
    TranslatorImage_Use(files, TRANSLATION_PATH);
    FILE *const log = tmpfile();
    Log_SetFile(log);
    PASTES pastes = {};
    TranslatorImage_Load("A.PI", 3, 1, true, M_Paste, &pastes);
    Log_SetFile(nullptr);
    TranslatorImage_Use(nullptr, nullptr);
    TestImageEdit_End(files);
    CHECK_EQ_INT(pastes.count, 0);
    char *const logged = M_Logged(log);
    const char *const skipped =
        "images/A.PI.png skipped: it is 2x1, and the data file 3x1";
    CHECK(strstr(logged, skipped) != nullptr);
    Mem_Free(logged);
    fclose(log);
}

TEST(load_warns_about_magenta_without_transparency)
{
    VFS *const files = TestImageEdit_Begin("magenta", "A.PI", &m_Image);
    TranslatorImage_Use(files, TRANSLATION_PATH);
    FILE *const log = tmpfile();
    Log_SetFile(log);
    PASTES pastes = {};
    TranslatorImage_Load("A.PI", 2, 1, true, M_Paste, &pastes);
    char *const quiet = M_Logged(log);
    CHECK(strstr(quiet, "#FF00FF") == nullptr);
    Mem_Free(quiet);
    TranslatorImage_Load("A.PI", 2, 1, false, M_Paste, &pastes);
    Log_SetFile(nullptr);
    TranslatorImage_Use(nullptr, nullptr);
    TestImageEdit_End(files);
    CHECK_EQ_INT(pastes.count, 2);
    char *const logged = M_Logged(log);
    CHECK(strstr(logged, "images/A.PI.png: #FF00FF pixels keep") != nullptr);
    Mem_Free(logged);
    fclose(log);
}

TEST(pixel_keeps_below_half_alpha_and_clears_on_opaque_magenta)
{
    const uint8_t faint[4] = { 255, 0, 255, 127 };
    const uint8_t magenta[4] = { 255, 0, 255, 128 };
    const uint8_t pink[4] = { 255, 1, 255, 255 };
    CHECK(TranslatorImage_Pixel(faint) == TRANSLATOR_PIXEL_KEEP);
    CHECK(TranslatorImage_Pixel(magenta) == TRANSLATOR_PIXEL_CLEAR);
    CHECK(TranslatorImage_Pixel(pink) == TRANSLATOR_PIXEL_COLOR);
}

TEST(nearest_color_starts_at_first_and_takes_the_lowest_on_a_tie)
{
    GFX_COLOR palette[16];
    for (int32_t i = 0; i < 16; i++) {
        palette[i] = (GFX_COLOR) { 200, 200, 200, 255 };
    }
    palette[0] = (GFX_COLOR) { 0, 0, 0, 255 };
    palette[3] = (GFX_COLOR) { 100, 0, 0, 255 };
    palette[9] = (GFX_COLOR) { 100, 0, 0, 255 };
    const uint8_t black[3] = { 0, 0, 0 };
    const uint8_t red[3] = { 90, 10, 0 };
    CHECK_EQ_INT(TranslatorImage_NearestColor(palette, 0, black), 0);
    CHECK_EQ_INT(TranslatorImage_NearestColor(palette, 1, black), 3);
    CHECK_EQ_INT(TranslatorImage_NearestColor(palette, 0, red), 3);
    CHECK_EQ_INT(TranslatorImage_NearestColor(palette, 4, red), 9);
}
