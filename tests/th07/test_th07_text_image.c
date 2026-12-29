#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/test_engine_file.h"
#include "tests/test_fonts.h"
#include "tests/th07/th07_anm_builder.h"
#include "tests/th07/th07_data.h"
#include "th07/anm.h"
#include "th07/data.h"
#include "th07/engine_config.h"
#include "th07/gui.h"
#include "th07/strings.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/image.h"
#include "core/io/writer.h"
#include "core/text/font_registry.h"
#include "stg/random.h"

#include <SDL3/SDL.h>

#define M_NAMEPLATE_SCRIPT 0x702

static const TH07_DATA_FILE m_Version = { "th07_0100b.ver", "0100b" };

// Writes name's png of width x height directly in directory, a top-level
// file, not under a "data/" path.
static void M_WriteNameplate(
    const char *const directory, const char *const name, const int32_t width,
    const int32_t height)
{
    IMAGE image = Image_Create(width, height, &g_HeapAllocator);
    for (int32_t i = 0; i < width * height; i++) {
        image.pixels[i * 4] = 0xff;
        image.pixels[i * 4 + 3] = 0xff;
    }
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Image_EncodePng(&image, &writer);
    size_t size;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    char *const path = Str_Format("%s/%s", directory, name);
    CHECK(SDL_SaveFile(path, bytes, size));
    Mem_Free(path);
    Allocator_Free(&g_HeapAllocator, bytes, size);
    Image_Free(&image);
}

// Sets up a four-sprite text.anm at 0x700 (as data/text.anm does) and,
// when with_images is set, the nameplate images.
static char *M_SetUp(const char *const case_name, const bool with_images)
{
    char *const directory = TestDir_Prepare(case_name);
    Th07Data_WriteArchive(directory, &m_Version, 1);
    Th07Data_WriteMusic(directory, nullptr, 0);

    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 16, 16, "@");
    for (int32_t i = 0; i < 4; i++) {
        AnmBuilder_AddSprite(anm, i, 0.0f, 0.0f, 16.0f, 16.0f);
    }
    AnmBuilder_WriteFile(&builder, directory, "text.anm");

    if (with_images) {
        M_WriteNameplate(directory, "ti_bosstitle.png", 384, 64);
        M_WriteNameplate(directory, "ti_bossname.png", 384, 64);
    }

    CHECK(Result_Log(Th07Data_Mount(directory), LOG_LEVEL_ERROR));
    Random_Seed(4);
    Anm_Init(&g_HeapAllocator);
    CHECK(Result_Log(Anm_Load(0, "text.anm", 0x700), LOG_LEVEL_ERROR));
    return directory;
}

static void M_TearDown(char *const directory)
{
    Gui_FreeTextImages();
    Anm_Shutdown();
    Th07Data_Unmount();
    Mem_Free(directory);
}

#ifndef TEST_MS_GOTHIC
TEST(nameplate_images_replace_the_boss_title_and_name)
{
    char *const directory = M_SetUp("nameplate_images", /* with_images */ true);
    Gui_LoadTextImages();
    Gui_ShowStageImages(1);
    CHECK(Gui_TextImageReplaces(M_NAMEPLATE_SCRIPT));
    CHECK(Gui_TextImageReplaces(M_NAMEPLATE_SCRIPT + 1));
    M_TearDown(directory);
}

TEST(files_without_nameplate_images_keep_the_game_s_sprites)
{
    char *const directory =
        M_SetUp("no_nameplate_images", /* with_images */ false);
    Gui_LoadTextImages();
    Gui_ShowStageImages(1);
    CHECK(!Gui_TextImageReplaces(M_NAMEPLATE_SCRIPT));
    CHECK(!Gui_TextImageReplaces(M_NAMEPLATE_SCRIPT + 1));
    M_TearDown(directory);
}
#endif

// Skips the case in the MS Gothic build when the font is missing. A case
// calls it before it sets anything up.
static void M_RequireFont(void)
{
#ifdef TEST_MS_GOTHIC
    TestFonts_RequireMsGothic();
#endif
}

// Pins the registry to the font under test: the built-in IPA fonts, or MS
// Gothic from $OPENTOUHOU_MSGOTHIC.
static void M_UseFont(void)
{
#ifdef TEST_MS_GOTHIC
    size_t size;
    uint8_t *const data =
        TestFonts_ReadFile(TestFonts_RequireMsGothic(), &size);
    FontRegistry_Reset(false);
    CHECK(IS_OK(FontRegistry_Add("msgothic.ttc", data, size)));
    Mem_Free(data);
#else
    TestFonts_UseBuiltin();
#endif
}

static int32_t M_TextColumn(void)
{
    const IMAGE *const image = GfxRecorder_TextureImage(Anm_GetTexture(100));
    for (int32_t x = 0; x < image->width; x++) {
        for (int32_t y = 16; y < 31; y++) {
            if (image->pixels[((size_t)y * image->width + x) * 4 + 3] > 32) {
                return x;
            }
        }
    }
    return -1;
}

TEST(translated_text_uses_the_alignment_padding_of_translations)
{
    M_RequireFont();
    GfxRecorder_Start();
    char *const directory = M_SetUp("alignment_padding", false);
    M_UseFont();
    TestEngineFile_Load(
        EngineConfig_Load,
        "{text_layout: {"
        "  byte_grid_advance: false, measure_at_sprite_scale: false,"
        "}}");
    CHECK(IS_OK(Anm_InitText(nullptr)));
    CHECK(IS_OK(Anm_CreateTexture(100, 512, 64, ANM_TEXTURE_RGBA8)));
    const ANM_SPRITE sprite = {
        .slot = 100,
        .y0 = 16,
        .width = 128,
        .texture_width = 512,
        .texture_height = 64,
        .scale_x = 1,
        .scale_y = 1,
    };
    ANM_VM vm = { .sprite_data = &sprite, .font_width = 15, .font_height = 15 };
    CHECK(IS_OK(Anm_RenderText(&vm, ANM_TEXT_LEFT, 0xffffff, 0, "■")));
    const int32_t left = M_TextColumn();
    CHECK(left >= 0);
    CHECK(IS_OK(Anm_RenderText(&vm, ANM_TEXT_RIGHT, 0xffffff, 0, "■")));
    CHECK_EQ_INT(M_TextColumn() - left, 110);
    CHECK(IS_OK(Anm_RenderText(&vm, ANM_TEXT_CENTER, 0xffffff, 0, "■")));
    CHECK_EQ_INT(M_TextColumn() - left, 53);
    Anm_ShutdownText();
    EngineConfig_Free();
    M_TearDown(directory);
    GfxRecorder_Stop();
}
