#include "tests/test.h"
#include "tests/test_image_edit.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "pc98/translator/image.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    int32_t count;
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
    uint8_t first[4];
} PASTES;

static uint8_t m_Pixels[] = {
    255, 255, 255, 255, // white
    0,   0,   0,   0, // transparent
};

static const IMAGE m_Image = { .width = 2, .height = 1, .pixels = m_Pixels };

static void M_Paste(
    void *const target, const IMAGE *const source, const int32_t x,
    const int32_t y)
{
    PASTES *const pastes = target;
    pastes->count++;
    pastes->x = x;
    pastes->y = y;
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

TEST(load_pastes_each_image_edit_at_its_position)
{
    TEST_IMAGE_EDIT edit = TestImageEdit_Begin(
        "position", "'A.PI' = [{path = 'image.png', x = 3, y = 4}]\n",
        &m_Image);
    TranslatorImage_Use(edit.translation, edit.files);
    PASTES pastes = {};
    TranslatorImage_Load("A.PI", M_Paste, &pastes);
    TranslatorImage_Load("B.PI", M_Paste, &pastes);
    TranslatorImage_Use(nullptr, nullptr);
    CHECK_EQ_INT(pastes.count, 1);
    CHECK_EQ_INT(pastes.x, 3);
    CHECK_EQ_INT(pastes.y, 4);
    CHECK_EQ_INT(pastes.width, 2);
    CHECK_EQ_INT(pastes.height, 1);
    CHECK(memcmp(pastes.first, m_Pixels, 4) == 0);
    TestImageEdit_End(&edit);
}

TEST(load_pastes_nothing_without_a_translation)
{
    TEST_IMAGE_EDIT edit = TestImageEdit_Begin(
        "unset", "'A.PI' = [{path = 'image.png'}]\n", &m_Image);
    PASTES pastes = {};
    TranslatorImage_Load("A.PI", M_Paste, &pastes);
    CHECK_EQ_INT(pastes.count, 0);
    TestImageEdit_End(&edit);
}

TEST(load_skips_a_missing_image_with_a_warning)
{
    TEST_IMAGE_EDIT edit = TestImageEdit_Begin(
        "skips", "'A.PI' = [{path = 'gone.png'}]\n", nullptr);
    FILE *const log = tmpfile();
    Log_SetFile(log);
    TranslatorImage_Use(edit.translation, edit.files);
    PASTES pastes = {};
    TranslatorImage_Load("A.PI", M_Paste, &pastes);
    TranslatorImage_Use(nullptr, nullptr);
    Log_SetFile(nullptr);
    CHECK_EQ_INT(pastes.count, 0);
    char *const logged = M_Logged(log);
    const char *const missing =
        "line 1: image gone.png skipped: no such image file";
    CHECK(strstr(logged, missing) != nullptr);
    Mem_Free(logged);
    fclose(log);
    TestImageEdit_End(&edit);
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
