#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "th11/anm.h"
#include "th11/data.h"
#include "th11/settings.h"

#include "core/archive.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/image.h"
#include "core/io/file.h"
#include "core/io/writer.h"
#include "core/mods.h"
#include "core/vfs.h"
#include "stg/anm_image.h"
#include "stg/translator/anm.h"

#include <stdio.h>
#include <string.h>

#define M_SLOT 2
#define M_RETAIL_BATCH_COUNT 16

typedef struct {
    char *dir;
    char *mods;
    char *patches;
} M_FILES;

typedef struct {
    int32_t count;
} M_IMAGES;

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };

static const uint8_t m_Pixels[] = {
    30, 20, 10, 0, 60, 50, 40, 0, 90, 80, 70, 0, 120, 110, 100, 0,
};

static const uint8_t m_LowerPng[] = {
    255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 0, 0, 0, 0, 0, 0,
};

static const uint8_t m_UpperPng[] = {
    0, 0, 0, 0, 0, 0, 0, 0, 123, 45, 67, 255, 0, 0, 255, 255,
};

static const uint8_t m_ExternalPng[] = {
    10, 20, 30, 255, 40, 50, 60, 255, 70, 80, 90, 255,
};

static const uint8_t m_PiecePng[] = { 1, 2, 3, 68 };

static const uint32_t m_Args[] = { 10 };

static ANM_BUILDER m_Builder;

static uint8_t M_Channel(const uint8_t value, const SETTINGS_COLOR color)
{
    return color == SETTINGS_COLOR_16 ? (uint8_t)((value >> 4) * 17) : value;
}

static void M_WriteText(
    const char *const root, const char *const path, const char *const text)
{
    char *const full = Str_Format("%s/%s", root, path);
    char *const slash = strrchr(full, '/');
    *slash = '\0';
    CHECK(Result_Log(File_MakeDir(full), LOG_LEVEL_ERROR));
    *slash = '/';
    TestDir_Write(full, text, strlen(text));
    Mem_Free(full);
}

static void M_AddPatch(
    const char *const root, const char *const name, const char *const text)
{
    char *const path = Str_Format("%s/patch.ini", name);
    M_WriteText(root, path, text);
    Mem_Free(path);
}

static void M_Prepare(M_FILES *const files, const char *const name)
{
    files->dir = TestDir_Prepare(name);
    files->mods = Str_Format("%s/patches", files->dir);
    files->patches = Str_Format("%s/th11", files->mods);
    M_AddPatch(files->patches, "one", "");
}

static ANM_BUILDER_ANM *M_Begin(M_FILES *const files, const char *const name)
{
    M_Prepare(files, name);
    Th11Data_WriteArchive(files->dir, &m_Version, 1);
    AnmBuilder_Init(&m_Builder);
    ANM_BUILDER_ANM *const anm =
        AnmBuilder_Add(&m_Builder, 4, 1, "data/ascii/ascii.png");
    anm->format = ANM_TEXTURE_RGBA8;
    AnmBuilder_SetImage(
        anm, ANM_TEXTURE_RGBA8, 4, 1, m_Pixels, sizeof(m_Pixels));
    AnmBuilder_AddSprite(anm, 91, 0, 0, 2, 1);
    AnmBuilder_AddSprite(anm, 37, 2, 0, 2, 1);
    const int32_t script = AnmBuilder_BeginScript(anm, 123);
    AnmBuilder_Instr(anm, script, 2, 0, 0, m_Args, ARRAY_SIZE(m_Args));
    AnmBuilder_End(anm, script);
    return anm;
}

static void M_WritePng(
    const char *const root, const char *const path, const int32_t width,
    const int32_t height, const uint8_t *const rgba)
{
    IMAGE image = Image_Create(width, height, &g_HeapAllocator);
    memcpy(image.pixels, rgba, (size_t)width * height * 4);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Image_EncodePng(&image, &writer);
    size_t size = 0;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    CHECK(Result_Log(Writer_Close(&writer), LOG_LEVEL_ERROR));
    Image_Free(&image);
    M_WriteText(root, path, "");
    char *const full = Str_Format("%s/%s", root, path);
    TestDir_Write(full, bytes, size);
    Mem_Free(full);
    Mem_Free(bytes);
}

static void M_OpenMods(const M_FILES *const files, const char *const ids)
{
    VFS_SOURCE *source = nullptr;
    CHECK(Result_Log(
        Mods_OpenStack("th11", files->mods, ids, Host_GetFiles(), &source),
        LOG_LEVEL_ERROR));
    if (source != nullptr) {
        Vfs_MountSource(Host_GetFiles(), "", source, 100);
    }
}

static void M_Mount(
    const M_FILES *const files, const char *const ids,
    const SETTINGS_COLOR color)
{
    CHECK(Result_Log(Th11Data_Mount(files->dir), LOG_LEVEL_ERROR));
    if (ids != nullptr) {
        M_OpenMods(files, ids);
    }
    GfxRecorder_Start();
    Settings_Reset();
    SETTINGS settings = *g_Settings;
    settings.color = color;
    Settings_Set(&settings);
}

static void M_Stop(void)
{
    for (int32_t slot = 0; slot < ANM_FILE_COUNT; slot++) {
        Anm_Free(slot);
    }
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Settings_Reset();
}

static void M_End(M_FILES *const files)
{
    M_Stop();
    Mem_Free(files->patches);
    Mem_Free(files->mods);
    Mem_Free(files->dir);
}

static RESULT M_CollectImages(void *const user, const ANM_IMAGE *const image)
{
    M_IMAGES *const images = user;
    CHECK(image->width > 0 && image->height > 0);
    CHECK(image->pixels >= image->entry);
    images->count++;
    return OK;
}

static void M_CheckRetailBatch(const int32_t batch)
{
    READER reader;
    if (!Result_Log(Th11Data_OpenRetailArchive(&reader), LOG_LEVEL_ERROR)) {
        TEST_FAIL("cannot open retail archive");
        return;
    }
    ARCHIVE *archive = nullptr;
    if (!Result_Log(
            Archive_Open(&g_DataFormat, &reader, &g_HeapAllocator, &archive),
            LOG_LEVEL_ERROR)) {
        TEST_FAIL("cannot parse retail archive");
        return;
    }
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    M_FILES files;
    M_Prepare(&files, "retail_round_trip");
    M_OpenMods(&files, "one");
    GfxRecorder_Start();
    Settings_Reset();
    TRANSLATOR_ANM *const edits = TranslatorAnm_Create();
    int32_t count = 0;
    int32_t selected = 0;
    int32_t checked = 0;
    int32_t images = 0;
    for (int32_t i = 0; i < Archive_GetCount(archive); i++) {
        const ARCHIVE_ENTRY *const entry = Archive_GetEntry(archive, i);
        const char *const name = ArchiveEntry_GetName(entry);
        if (!Str_EndsWith(name, ".anm")) {
            continue;
        }
        if (count++ % M_RETAIL_BATCH_COUNT != batch) {
            continue;
        }
        selected++;
        uint8_t *original = nullptr;
        if (!Result_Log(
                Archive_Read(archive, entry, &original), LOG_LEVEL_ERROR)) {
            TEST_FAIL("cannot unpack %s", name);
            continue;
        }
        const size_t size = ArchiveEntry_GetSize(entry);
        M_IMAGES found = {};
        CHECK(Result_Log(
            AnmImage_Visit(original, size, M_CollectImages, &found),
            LOG_LEVEL_ERROR));
        images += found.count;
        uint8_t *copy = nullptr;
        size_t copy_size = 0;
        const RESULT translated = TranslatorAnm_Apply(
            edits, original, size, nullptr, nullptr, &copy, &copy_size);
        CHECK(Result_Log(translated, LOG_LEVEL_ERROR));
        if (IS_OK(translated)) {
            CHECK_EQ_INT(copy_size, size);
            CHECK(copy_size == size && memcmp(copy, original, size) == 0);
        }
        Mem_Free(copy);
        Allocator_Free(&g_HeapAllocator, original, size);
        const RESULT loaded = Anm_Load(M_SLOT, name);
        CHECK(Result_Log(loaded, LOG_LEVEL_ERROR));
        if (IS_OK(loaded)) {
            CHECK(Anm_GetFile(M_SLOT) != nullptr);
            checked++;
        }
        Anm_Free(M_SLOT);
    }
    CHECK_EQ_INT(count, 44);
    CHECK(selected > 0);
    CHECK_EQ_INT(checked, selected);
    printf(
        "round-tripped %d/%d retail ANMs, %d embedded images, batch %d/%d\n",
        checked, count, images, batch + 1, M_RETAIL_BATCH_COUNT);
    TranslatorAnm_Free(edits);
    Archive_Close(archive);
    M_End(&files);
}

TEST(actual_mod_layers_edit_scripts_sprites_and_texture_pixels)
{
    for (SETTINGS_COLOR color = SETTINGS_COLOR_32; color <= SETTINGS_COLOR_16;
         color++) {
        M_FILES files;
        M_Begin(&files, "mod_layers");
        AnmBuilder_WriteFile(&m_Builder, files.dir, "menu.anm");
        M_AddPatch(files.patches, "two", "needs = one\n");
        M_WriteText(
            files.patches, "one/th11/anm/menu.toml",
            "[scripts]\n\"0.0\" = {time = 7}\n");
        M_WriteText(
            files.patches, "two/th11/anm/menu.toml",
            "[sprites]\n1 = [3, 0, 1, 1]\n[scripts]\n\"0.0\" = {args = [0.5], "
            "mask = 5}\n");
        M_WritePng(
            files.patches, "one/th11/data/ascii/ascii.png", 4, 1, m_LowerPng);
        M_WritePng(
            files.patches, "two/th11/data/ascii/ascii.png", 4, 1, m_UpperPng);
        M_Mount(&files, "two", color);
        CHECK(Result_Log(Anm_Load(M_SLOT, "menu.anm"), LOG_LEVEL_ERROR));
        const ANM_FILE *const file = Anm_GetFile(M_SLOT);
        CHECK(file != nullptr);
        CHECK_EQ_INT(file->scripts[0].instrs[0].time, 7);
        CHECK_EQ_INT(file->scripts[0].instrs[0].param_mask, 5);
        CHECK(file->scripts[0].instrs[0].args[0].f == 0.5f);
        CHECK(file->sprites[1].x0 == 3.0f && file->sprites[1].width == 1.0f);
        const uint8_t *const pixels = GfxRecorder_TexturePixels(
            Anm_GetTexture(ANM_SLOT_TEXTURE(M_SLOT, 0)));
        CHECK_EQ_INT(pixels[0], 255);
        CHECK_EQ_INT(pixels[1], 0);
        CHECK_EQ_INT(pixels[3], 255);
        CHECK_EQ_INT(pixels[4], 0);
        CHECK_EQ_INT(pixels[5], 255);
        CHECK_EQ_INT(pixels[7], 255);
        CHECK_EQ_INT(pixels[8], M_Channel(70, color));
        CHECK_EQ_INT(pixels[9], M_Channel(80, color));
        CHECK_EQ_INT(pixels[10], M_Channel(90, color));
        CHECK_EQ_INT(pixels[11], 0);
        CHECK_EQ_INT(pixels[12], 0);
        CHECK_EQ_INT(pixels[13], 0);
        CHECK_EQ_INT(pixels[14], 255);
        CHECK_EQ_INT(pixels[15], 255);
        M_End(&files);
    }
}

TEST(flat_image_paths_are_resolved_by_the_native_embedded_name)
{
    M_FILES files;
    M_Begin(&files, "flat_images");
    AnmBuilder_WriteFile(&m_Builder, files.dir, "menu.anm");
    M_WritePng(files.patches, "one/th11/ascii.png", 4, 1, m_LowerPng);
    M_Mount(&files, "one", SETTINGS_COLOR_32);
    CHECK(Result_Log(Anm_Load(M_SLOT, "menu.anm"), LOG_LEVEL_ERROR));
    const uint8_t *const pixels =
        GfxRecorder_TexturePixels(Anm_GetTexture(ANM_SLOT_TEXTURE(M_SLOT, 0)));
    CHECK_EQ_INT(pixels[0], 255);
    CHECK_EQ_INT(pixels[1], 0);
    CHECK_EQ_INT(pixels[5], 255);
    CHECK_EQ_INT(pixels[8], 70);
    CHECK_EQ_INT(pixels[11], 0);
    M_End(&files);
}

TEST(unedited_external_files_keep_their_bytes_and_native_color_processing)
{
    for (SETTINGS_COLOR color = SETTINGS_COLOR_32; color <= SETTINGS_COLOR_16;
         color++) {
        M_FILES files;
        ANM_BUILDER_ANM *const anm = M_Begin(&files, "unedited_external");
        anm->image_pixels = nullptr;
        anm->name = "external.png";
        anm->offset_x = 3;
        M_WritePng(files.dir, "external.png", 4, 1, m_UpperPng);
        size_t size = 0;
        uint8_t *const bytes = AnmBuilder_Build(&m_Builder, &size);
        Th11Data_WriteFile(files.dir, "menu.anm", bytes, size);
        M_Mount(&files, nullptr, color);
        CHECK(Result_Log(Anm_Load(M_SLOT, "menu.anm"), LOG_LEVEL_ERROR));
        uint8_t expected[16];
        memcpy(
            expected,
            GfxRecorder_TexturePixels(
                Anm_GetTexture(ANM_SLOT_TEXTURE(M_SLOT, 0))),
            sizeof(expected));
        M_Stop();
        M_Mount(&files, "one", color);
        READER reader;
        CHECK(Result_Log(
            Vfs_Open(Host_GetFiles(), "menu.anm", VFS_IN_MEMORY, &reader),
            LOG_LEVEL_ERROR));
        CHECK_EQ_INT(Reader_Size(&reader), size);
        CHECK(memcmp(Reader_Borrow(&reader, size), bytes, size) == 0);
        Reader_Close(&reader);
        CHECK(Result_Log(Anm_Load(M_SLOT, "menu.anm"), LOG_LEVEL_ERROR));
        CHECK(
            memcmp(
                GfxRecorder_TexturePixels(
                    Anm_GetTexture(ANM_SLOT_TEXTURE(M_SLOT, 0))),
                expected, sizeof(expected))
            == 0);
        Mem_Free(bytes);
        M_End(&files);
    }
}

TEST(pieces_embed_the_external_crop_before_native_quantization)
{
    for (SETTINGS_COLOR color = SETTINGS_COLOR_32; color <= SETTINGS_COLOR_16;
         color++) {
        M_FILES files;
        ANM_BUILDER_ANM *const anm = M_Begin(&files, "external_pieces");
        anm->image_pixels = nullptr;
        anm->name = "external.png";
        anm->width = 2;
        anm->offset_x = 1;
        AnmBuilder_WriteFile(&m_Builder, files.dir, "menu.anm");
        M_WritePng(files.dir, "external.png", 3, 1, m_ExternalPng);
        M_WritePng(files.patches, "one/th11/piece.png", 1, 1, m_PiecePng);
        M_WriteText(
            files.patches, "one/th11/anm/menu.toml",
            "[pieces]\n0 = [{path = \"piece.png\"}]\n");
        M_Mount(&files, "one", color);
        CHECK(Result_Log(Anm_Load(M_SLOT, "menu.anm"), LOG_LEVEL_ERROR));
        GFX_TEXTURE *const texture =
            Anm_GetTexture(ANM_SLOT_TEXTURE(M_SLOT, 0));
        CHECK_EQ_INT(GfxTexture_GetWidth(texture), 2);
        CHECK_EQ_INT(GfxTexture_GetHeight(texture), 1);
        const uint8_t *const pixels = GfxRecorder_TexturePixels(texture);
        CHECK_EQ_INT(pixels[0], M_Channel(1, color));
        CHECK_EQ_INT(pixels[1], M_Channel(2, color));
        CHECK_EQ_INT(pixels[2], M_Channel(3, color));
        CHECK_EQ_INT(pixels[3], 68);
        CHECK_EQ_INT(pixels[4], M_Channel(70, color));
        CHECK_EQ_INT(pixels[5], M_Channel(80, color));
        CHECK_EQ_INT(pixels[6], M_Channel(90, color));
        CHECK_EQ_INT(pixels[7], 255);
        M_End(&files);
    }
}

TEST(pieces_leave_screen_render_targets_as_render_targets)
{
    M_FILES files;
    ANM_BUILDER_ANM *const anm = M_Begin(&files, "render_target");
    anm->image_pixels = nullptr;
    anm->name = "@R";
    AnmBuilder_WriteFile(&m_Builder, files.dir, "menu.anm");
    M_WritePng(files.patches, "one/th11/piece.png", 1, 1, m_PiecePng);
    M_WriteText(
        files.patches, "one/th11/anm/menu.toml",
        "[pieces]\n0 = [{path = \"piece.png\"}]\n");
    M_Mount(&files, "one", SETTINGS_COLOR_32);
    CHECK(Result_Log(Anm_Load(M_SLOT, "menu.anm"), LOG_LEVEL_ERROR));
    GFX_TEXTURE *const texture = Anm_GetTexture(ANM_SLOT_TEXTURE(M_SLOT, 0));
    CHECK(GfxTexture_IsTarget(texture));
    CHECK_EQ_INT(GfxTexture_GetWidth(texture), 640);
    CHECK_EQ_INT(GfxTexture_GetHeight(texture), 480);
    M_End(&files);
}

TEST(a_real_front_file_takes_patches_through_the_actual_mod_vfs)
{
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    M_FILES files;
    M_Prepare(&files, "retail_front");
    M_WriteText(
        files.patches, "one/th11/anm/front.toml",
        "[sprites]\n0 = [1, 2, 3, 4]\n[scripts]\n\"0.0\" = {time = 7}\n");
    M_OpenMods(&files, "one");
    GfxRecorder_Start();
    Settings_Reset();
    CHECK(Result_Log(Anm_Load(M_SLOT, "front.anm"), LOG_LEVEL_ERROR));
    const ANM_FILE *const file = Anm_GetFile(M_SLOT);
    CHECK(file != nullptr);
    CHECK(file->sprites[0].x0 == 1.0f && file->sprites[0].y0 == 2.0f);
    CHECK(file->sprites[0].width == 3.0f && file->sprites[0].height == 4.0f);
    CHECK_EQ_INT(file->scripts[0].instrs[0].time, 7);
    M_End(&files);
}

TEST(retail_anm_batch_1_round_trips_and_loads)
{
    M_CheckRetailBatch(0);
}

TEST(retail_anm_batch_2_round_trips_and_loads)
{
    M_CheckRetailBatch(1);
}

TEST(retail_anm_batch_3_round_trips_and_loads)
{
    M_CheckRetailBatch(2);
}

TEST(retail_anm_batch_4_round_trips_and_loads)
{
    M_CheckRetailBatch(3);
}

TEST(retail_anm_batch_5_round_trips_and_loads)
{
    M_CheckRetailBatch(4);
}

TEST(retail_anm_batch_6_round_trips_and_loads)
{
    M_CheckRetailBatch(5);
}

TEST(retail_anm_batch_7_round_trips_and_loads)
{
    M_CheckRetailBatch(6);
}

TEST(retail_anm_batch_8_round_trips_and_loads)
{
    M_CheckRetailBatch(7);
}

TEST(retail_anm_batch_9_round_trips_and_loads)
{
    M_CheckRetailBatch(8);
}

TEST(retail_anm_batch_10_round_trips_and_loads)
{
    M_CheckRetailBatch(9);
}

TEST(retail_anm_batch_11_round_trips_and_loads)
{
    M_CheckRetailBatch(10);
}

TEST(retail_anm_batch_12_round_trips_and_loads)
{
    M_CheckRetailBatch(11);
}

TEST(retail_anm_batch_13_round_trips_and_loads)
{
    M_CheckRetailBatch(12);
}

TEST(retail_anm_batch_14_round_trips_and_loads)
{
    M_CheckRetailBatch(13);
}

TEST(retail_anm_batch_15_round_trips_and_loads)
{
    M_CheckRetailBatch(14);
}

TEST(retail_anm_batch_16_round_trips_and_loads)
{
    M_CheckRetailBatch(15);
}
