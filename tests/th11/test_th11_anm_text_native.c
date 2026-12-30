#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_fonts.h"
#include "th11/anm.h"

#include "core/base/utils.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "core/text/font_registry.h"

#include <SDL3/SDL.h>
#include <string.h>

#define M_TEXTURE 100

typedef struct {
    const char *name;
    const char *text;
    ANM_TEXT_FONT font;
    bool plain;
    int32_t spacing;
    uint32_t color;
} M_REFERENCE;

// Match the measured Windows profile: both Mincho requests resolve to
// MS Gothic, at weights 700 and 700 for the large and small resources.
static const M_REFERENCE m_References[] = {
    { "japanese", "東方", ANM_TEXT_GOTHIC, false, 0, 0xffffff },
    { "english", "Reimu A1", ANM_TEXT_GOTHIC, false, 0, 0xffffff },
    { "plain", "Reimu東", ANM_TEXT_GOTHIC, true, 0, 0x2040c0 },
    { "small", "ふりがな", ANM_TEXT_SMALL_GOTHIC, false, 8, 0xffffff },
    { "pairs", "ABCD", ANM_TEXT_GOTHIC, false, 8, 0xffffff },
    { "odd_direct", "A", ANM_TEXT_GOTHIC, false, 0, 0xffffff },
    { "odd_spaced", "A", ANM_TEXT_GOTHIC, false, 8, 0xffffff },
    // The CP932 pairs are 41 82 / A0: split lead and reserved trailing byte.
    { "mixed", "Aあ", ANM_TEXT_SMALL_GOTHIC, false, 8, 0xffffff },
    { "mixed_internal", "Aああ", ANM_TEXT_SMALL_GOTHIC, false, 8, 0xffffff },
    { "mixed_ascii", "Aあb", ANM_TEXT_SMALL_GOTHIC, false, 8, 0xffffff },
    { "mincho", "東方Ab", ANM_TEXT_MINCHO, false, 0, 0xffffff },
    { "small_mincho", "東方Ab", ANM_TEXT_SMALL_MINCHO, false, 0, 0xffffff },
};

static const int32_t m_FilteredReferences[] = { 0, 2, 4 };

static const IMAGE *M_Image(void)
{
    return GfxRecorder_TextureImage(Anm_GetTexture(M_TEXTURE));
}

static void M_Teardown(void)
{
    Anm_FreeTexture(M_TEXTURE);
    Anm_ShutdownText();
    GfxRecorder_Stop();
    FontRegistry_Reset(false);
}

static const char *M_RequireReference(void)
{
    const char *const path = SDL_getenv("TH11_TEXT_REFERENCE");
    if (path == nullptr || path[0] == '\0') {
        TEST_SKIP("$TH11_TEXT_REFERENCE names no native GDI pixel references");
    }
    TestFonts_RequireMsGothic();
    return path;
}

static void M_SetupNative(void)
{
    size_t size;
    uint8_t *const data =
        TestFonts_ReadFile(TestFonts_RequireMsGothic(), &size);
    FontRegistry_Reset(false);
    CHECK(Result_Ignore(FontRegistry_Add("native reference font", data, size)));
    Mem_Free(data);
    GfxRecorder_Start();
    CHECK(Result_Ignore(Anm_InitText("ＭＳ ゴシック")));
}

static void M_CompareReference(
    const char *const path, const IMAGE *const image, const bool packed)
{
    READER reader;
    CHECK(Result_Ignore(Reader_OpenFile(&reader, path)));
    const int32_t channels = packed ? 2 : 4;
    const size_t count = (size_t)image->width * image->height;
    CHECK(Reader_Size(&reader) >= count * channels);
    int32_t different = 0;
    int32_t ink = 0;
    for (size_t i = 0; i < count; i++) {
        uint8_t expected[4];
        if (packed) {
            const uint16_t pixel = Reader_ReadU16(&reader);
            expected[0] = (uint8_t)(((pixel >> 8) & 15) * 17);
            expected[1] = (uint8_t)(((pixel >> 4) & 15) * 17);
            expected[2] = (uint8_t)((pixel & 15) * 17);
            expected[3] = (uint8_t)((pixel >> 12) * 17);
        } else {
            const uint32_t pixel = Reader_ReadU32(&reader);
            expected[0] = (uint8_t)(pixel >> 16);
            expected[1] = (uint8_t)(pixel >> 8);
            expected[2] = (uint8_t)pixel;
            expected[3] = (uint8_t)(pixel >> 24);
        }
        ink += expected[3] != 0;
        if (memcmp(expected, &image->pixels[i * 4], 4) != 0) {
            if (different == 0) {
                TEST_FAIL(
                    "%s first different pixel (%zu,%zu): expected %u,%u,%u,%u "
                    "got %u,%u,%u,%u",
                    path, i % image->width, i / image->width, expected[0],
                    expected[1], expected[2], expected[3], image->pixels[i * 4],
                    image->pixels[i * 4 + 1], image->pixels[i * 4 + 2],
                    image->pixels[i * 4 + 3]);
            }
            different++;
        }
    }
    CHECK_EQ_INT(different, 0);
    CHECK(ink > 0);
    const char *const dump = SDL_getenv("TH11_TEXT_DUMP");
    if (different != 0 && dump != nullptr) {
        const char *const name = strrchr(path, '/');
        char *const actual =
            Str_Format("%s/%s.rgba", dump, name != nullptr ? name + 1 : path);
        WRITER writer;
        CHECK(Result_Ignore(Writer_OpenFile(&writer, actual)));
        Writer_WriteBytes(&writer, image->pixels, count * 4);
        CHECK(Result_Ignore(Writer_Close(&writer)));
        Mem_Free(actual);
    }
    Reader_Close(&reader);
    CHECK(Result_Ignore(Reader_Result(&reader)));
}

TEST(native_windows_gdi_glyphs_match_the_complete_identity_size_path)
{
    const char *const directory = M_RequireReference();
    M_SetupNative();
    CHECK(Result_Ignore(
        Anm_CreateTexture(M_TEXTURE, 1024, 36, ANM_TEXTURE_RGBA8)));
    const ANM_SPRITE sprite = {
        .texture = M_TEXTURE,
        .x1 = 1024,
        .y1 = 36,
        .width = 1024,
        .height = 36,
    };
    ANM_VM vm = { .sprite_data = &sprite, .font_height = 17 };
    for (size_t i = 0; i < ARRAY_SIZE(m_References); i++) {
        const M_REFERENCE *const reference = &m_References[i];
        vm.plain_text = reference->plain;
        CHECK(Result_Ignore(Anm_RenderText(
            &vm, ANM_TEXT_LEFT, 16, reference->color, 0x301008, reference->font,
            reference->spacing, reference->text)));
        char *const path = Str_Format("%s/%s.raw", directory, reference->name);
        M_CompareReference(path, M_Image(), true);
        Mem_Free(path);
    }
    M_Teardown();
}

TEST(native_windows_gdi_and_d3dx37_match_filtered_destination_pixels)
{
    const char *const directory = M_RequireReference();
    M_SetupNative();
    for (size_t sample = 0; sample < ARRAY_SIZE(m_FilteredReferences);
         sample++) {
        const M_REFERENCE *const reference =
            &m_References[m_FilteredReferences[sample]];
        const int32_t width = sample == 2 ? 64 : 128;
        for (int32_t format = 0; format < 2; format++) {
            CHECK(Result_Ignore(Anm_CreateTexture(
                M_TEXTURE, width, 17,
                format == 0 ? ANM_TEXTURE_RGBA8 : ANM_TEXTURE_A4R4G4B4)));
            const ANM_SPRITE sprite = {
                .texture = M_TEXTURE,
                .x1 = width,
                .y1 = 17,
                .width = width,
                .height = 17,
            };
            ANM_VM vm = {
                .sprite_data = &sprite,
                .font_height = 17,
                .plain_text = reference->plain,
            };
            CHECK(Result_Ignore(Anm_RenderText(
                &vm, ANM_TEXT_LEFT, 16, reference->color, 0x301008,
                reference->font, reference->spacing, reference->text)));
            char *const path =
                Str_Format("%s/%s-%d.raw", directory, reference->name, format);
            M_CompareReference(path, M_Image(), format != 0);
            Mem_Free(path);
            Anm_FreeTexture(M_TEXTURE);
        }
    }
    M_Teardown();
}
