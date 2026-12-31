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
#include "core/gfx/texture.h"
#include "core/host.h"
#include "core/io/writer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define M_SLOT 2
#define M_RETAIL_BATCH_COUNT 16

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };

static const uint8_t m_Pixels[] = {
    30, 20, 10, 255, 60, 50, 40, 128, 90, 80, 70, 0, 120, 110, 100, 255,
};

static const uint8_t m_Rgba[] = { 30, 20, 10, 128 };

static const uint8_t m_Rgb[] = { 30, 20, 10 };

static const uint8_t m_A1[] = { 0x1f, 0xfc };

static const uint8_t m_R5[] = { 0xe0, 0x07 };

static const uint8_t m_A4[] = { 0x3f, 0xa5 };

static const uint8_t *const m_FormatPixels[] = {
    m_Rgba, m_A1, m_R5, m_Rgb, m_A4,
};

static const size_t m_FormatSizes[] = {
    sizeof(m_Rgba), sizeof(m_A1), sizeof(m_R5), sizeof(m_Rgb), sizeof(m_A4),
};

static const uint8_t m_CropPixels[] = {
    1, 2, 3, 255, 100, 60, 20, 255, 9, 8, 7, 0,
};

static const uint8_t m_SameSizePixels[] = { 90, 30, 10, 255, 30, 50, 70, 255 };
static ANM_BUILDER m_Builder;
static ANM_BUILDER_ANM *m_Anm;
static char *m_Directory;

static void M_Begin(void)
{
    Settings_Reset();
    AnmBuilder_Init(&m_Builder);
    m_Anm = AnmBuilder_Add(&m_Builder, 4, 4, "@");
    AnmBuilder_AddSprite(m_Anm, 91, 1.0f, 2.0f, 2.0f, 1.0f);
    AnmBuilder_End(m_Anm, AnmBuilder_BeginScript(m_Anm, 37));
}

static RESULT M_LoadHeadlessBytes(
    const char *const name, const uint8_t *const data, const size_t size)
{
    m_Directory = TestDir_Prepare(name);
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
    Th11Data_WriteFile(m_Directory, "test.anm", data, size);
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    return Anm_Load(M_SLOT, "test.anm");
}

static RESULT M_LoadBytes(
    const char *const name, const uint8_t *const data, const size_t size)
{
    GfxRecorder_Start();
    return M_LoadHeadlessBytes(name, data, size);
}

static RESULT M_LoadBuilt(const char *const name, const bool headless)
{
    size_t size;
    uint8_t *const data = AnmBuilder_Build(&m_Builder, &size);
    const RESULT result = headless //
        ? M_LoadHeadlessBytes(name, data, size)
        : M_LoadBytes(name, data, size);
    Allocator_Free(&g_HeapAllocator, data, size);
    return result;
}

static RESULT M_Load(const char *const name)
{
    return M_LoadBuilt(name, false);
}

static void M_End(void)
{
    for (int32_t slot = 0; slot < ANM_FILE_COUNT; slot++) {
        Anm_Free(slot);
    }
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
    m_Directory = nullptr;
    Settings_Reset();
}

static void M_PutU32(
    uint8_t *const bytes, const size_t offset, const uint32_t value)
{
    for (int32_t i = 0; i < 4; i++) {
        bytes[offset + i] = (uint8_t)(value >> (i * 8));
    }
}

static uint32_t M_GetU32(const uint8_t *const bytes, const size_t offset)
{
    uint32_t value = 0;
    for (int32_t i = 0; i < 4; i++) {
        value |= (uint32_t)bytes[offset + i] << (i * 8);
    }
    return value;
}

static void M_CheckFailure(
    const char *const name, const uint8_t *const bytes, const size_t size)
{
    const RESULT result = M_LoadBytes(name, bytes, size);
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    CHECK(Anm_GetFile(M_SLOT) == nullptr);
    CHECK(Anm_GetTexture(ANM_SLOT_TEXTURE(M_SLOT, 0)) == nullptr);
    M_End();
}

static void M_WritePng(
    const char *const name, const uint8_t *const pixels, const int32_t width,
    const int32_t height)
{
    IMAGE image = Image_Create(width, height, &g_HeapAllocator);
    memcpy(image.pixels, pixels, (size_t)width * height * 4);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Image_EncodePng(&image, &writer);
    size_t size;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    CHECK(Result_Log(Writer_Close(&writer), LOG_LEVEL_ERROR));
    Th11Data_WriteFile(m_Directory, name, bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
    Image_Free(&image);
}

static void M_CheckRetailBatch(const int32_t batch)
{
    READER reader;
    if (!Result_Log(Th11Data_OpenRetailArchive(&reader), LOG_LEVEL_ERROR)) {
        TEST_FAIL("cannot open retail archive");
        return;
    }
    ARCHIVE *archive;
    if (!Result_Log(
            Archive_Open(&g_DataFormat, &reader, &g_HeapAllocator, &archive),
            LOG_LEVEL_ERROR)) {
        TEST_FAIL("cannot parse retail archive");
        return;
    }
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    Settings_Reset();
    int32_t count = 0;
    int32_t loaded = 0;
    for (int32_t i = 0; i < Archive_GetCount(archive); i++) {
        const char *const name =
            ArchiveEntry_GetName(Archive_GetEntry(archive, i));
        const size_t length = strlen(name);
        if (length < 4 || strcmp(name + length - 4, ".anm") != 0) {
            continue;
        }
        if (count++ % M_RETAIL_BATCH_COUNT != batch) {
            continue;
        }
        const RESULT result = Anm_Load(M_SLOT, name);
        if (Result_Log(result, LOG_LEVEL_ERROR)) {
            const ANM_FILE *const file = Anm_GetFile(M_SLOT);
            CHECK(file != nullptr && file->loaded);
            loaded++;
        } else {
            TEST_FAIL("cannot load retail ANM %s", name);
        }
        Anm_Free(M_SLOT);
    }
    printf(
        "loaded %d of %d retail ANMs in batch %d/%d\n", loaded, count,
        batch + 1, M_RETAIL_BATCH_COUNT);
    CHECK(count > 0);
    Archive_Close(archive);
    Th11Data_Unmount();
    GfxRecorder_Stop();
}

TEST(loads_version_7_sprites_and_scripts_in_table_order)
{
    M_Begin();
    CHECK(Result_Log(M_Load("sprites"), LOG_LEVEL_ERROR));
    const ANM_FILE *const file = Anm_GetFile(M_SLOT);
    CHECK_EQ_INT(ANM_FILE_COUNT, 32);
    CHECK_EQ_INT(file->sprite_count, 1);
    CHECK_EQ_INT(file->script_count, 1);
    const ANM_SPRITE *const sprite = &file->sprites[0];
    CHECK(sprite->x0 == 1.0f && sprite->y0 == 2.0f);
    CHECK(sprite->x1 == 3.0f && sprite->y1 == 3.0f);
    CHECK(sprite->u0 == 0.25f && sprite->v0 == 0.5f);
    CHECK(sprite->width == 2.0f && sprite->height == 1.0f);
    CHECK_EQ_INT(file->scripts[0].count, 1);
    CHECK_EQ_INT(file->scripts[0].instrs[0].opcode, -1);
    M_End();
}

TEST(numbers_chain_entries_sequentially_and_uses_the_last_file_slot)
{
    M_Begin();
    ANM_BUILDER_ANM *const second = AnmBuilder_Add(&m_Builder, 8, 8, "@");
    AnmBuilder_AddSprite(second, 4, 2.0f, 3.0f, 4.0f, 5.0f);
    AnmBuilder_End(second, AnmBuilder_BeginScript(second, 800));
    CHECK(Result_Log(M_Load("chain"), LOG_LEVEL_ERROR));
    const ANM_FILE *const file = Anm_GetFile(M_SLOT);
    CHECK_EQ_INT(file->texture_count, 2);
    CHECK_EQ_INT(file->sprite_count, 2);
    CHECK_EQ_INT(file->script_count, 2);
    CHECK_EQ_INT(file->sprites[1].texture, ANM_SLOT_TEXTURE(M_SLOT, 1));
    CHECK(
        Result_Log(Anm_Load(ANM_FILE_COUNT - 1, "test.anm"), LOG_LEVEL_ERROR));
    CHECK(Anm_GetFile(ANM_FILE_COUNT - 1) != nullptr);
    CHECK(Anm_GetFile(-1) == nullptr && Anm_GetFile(ANM_FILE_COUNT) == nullptr);
    M_End();
}

TEST(loads_more_than_thirty_two_chunks_without_file_slot_collisions)
{
    M_Begin();
    size_t size;
    uint8_t *const chunk = AnmBuilder_Build(&m_Builder, &size);
    const int32_t count = 33;
    uint8_t *const bytes = Mem_AllocArr((size_t)count, size);
    for (int32_t i = 0; i < count; i++) {
        memcpy(bytes + (size_t)i * size, chunk, size);
        M_PutU32(
            bytes, (size_t)i * size + 36, i + 1 < count ? (uint32_t)size : 0);
    }
    Allocator_Free(&g_HeapAllocator, chunk, size);
    CHECK(Result_Log(
        M_LoadBytes("long_chain", bytes, size * count), LOG_LEVEL_ERROR));
    CHECK(
        Result_Log(Anm_Load(ANM_FILE_COUNT - 1, "test.anm"), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(Anm_GetFile(M_SLOT)->texture_count, count);
    CHECK_EQ_INT(Anm_GetFile(M_SLOT)->sprite_count, count);
    CHECK(Anm_GetTexture(ANM_SLOT_TEXTURE(M_SLOT, count - 1)) != nullptr);
    Anm_Free(M_SLOT);
    CHECK(Anm_GetTexture(ANM_SLOT_TEXTURE(M_SLOT, count - 1)) == nullptr);
    CHECK(
        Anm_GetTexture(ANM_SLOT_TEXTURE(ANM_FILE_COUNT - 1, count - 1))
        != nullptr);
    Mem_Free(bytes);
    M_End();
}

TEST(caches_loaded_files_and_releases_all_owned_storage)
{
    M_Begin();
    CHECK(Result_Log(M_Load("cache"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_LoadCached(M_SLOT, "missing.anm"), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(Anm_GetFile(M_SLOT)->sprite_count, 1);
    Anm_Free(M_SLOT);
    CHECK(Anm_GetFile(M_SLOT) == nullptr);
    CHECK(Anm_GetTexture(ANM_SLOT_TEXTURE(M_SLOT, 0)) == nullptr);
    Anm_Free(M_SLOT);
    Anm_Free(-1);
    Anm_Free(ANM_FILE_COUNT);
    CHECK(Result_Log(Anm_LoadCached(M_SLOT, "test.anm"), LOG_LEVEL_ERROR));
    M_End();
}

TEST(reads_ten_word_instructions_and_converts_all_jump_kinds)
{
    M_Begin();
    m_Anm->script_count = 0;
    const int32_t script = AnmBuilder_BeginScript(m_Anm, 17);
    const uint32_t ten[10] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };
    AnmBuilder_Instr(m_Anm, script, 100, 3, 0x200, ten, 10);
    const uint32_t jump[2] = { 0, 8 };
    const int32_t jump_offset =
        AnmBuilder_Instr(m_Anm, script, 4, 4, 0, jump, 2);
    const uint32_t loop[3] = { 1, (uint32_t)jump_offset, 9 };
    const int32_t loop_offset =
        AnmBuilder_Instr(m_Anm, script, 5, 5, 0, loop, 3);
    int32_t condition_offsets[12];
    for (int16_t op = 28; op <= 39; op++) {
        const uint32_t condition[4] = { 1, 2, (uint32_t)loop_offset, 10 };
        condition_offsets[op - 28] =
            AnmBuilder_Instr(m_Anm, script, op, 6, 0, condition, 4);
    }
    ANM_BUILDER_SCRIPT *const built = &m_Anm->scripts[script];
    const uint32_t end_offset = (uint32_t)built->length;
    AnmBuilder_End(m_Anm, script);
    M_PutU32(built->bytes, (size_t)jump_offset + 8, end_offset);
    for (int32_t i = 1; i < 12; i += 2) {
        M_PutU32(built->bytes, (size_t)condition_offsets[i] + 16, end_offset);
    }
    CHECK(Result_Log(M_Load("instructions"), LOG_LEVEL_ERROR));
    const ANM_SCRIPT *const parsed = &Anm_GetFile(M_SLOT)->scripts[0];
    CHECK_EQ_INT(ANM_INSTR_ARG_COUNT, 10);
    CHECK_EQ_INT(parsed->instrs[0].args[9].i, 10);
    CHECK_EQ_INT(parsed->instrs[0].param_mask, 0x200);
    CHECK_EQ_INT(parsed->instrs[0].time, 3);
    CHECK_EQ_INT(parsed->instrs[1].args[0].i, 15);
    CHECK_EQ_INT(parsed->instrs[1].args[1].i, 8);
    CHECK_EQ_INT(parsed->instrs[2].args[1].i, 1);
    CHECK_EQ_INT(parsed->instrs[2].args[2].i, 9);
    for (int32_t i = 3; i < 15; i++) {
        CHECK_EQ_INT(parsed->instrs[i].args[2].i, (i - 3) % 2 == 0 ? 2 : 15);
        CHECK_EQ_INT(parsed->instrs[i].args[3].i, 10);
    }
    M_End();
}

TEST(embedded_pixels_keep_transparent_colors_and_pad_the_texture)
{
    M_Begin();
    AnmBuilder_SetImage(
        m_Anm, ANM_TEXTURE_RGBA8, 2, 2, m_Pixels, sizeof(m_Pixels));
    CHECK(Result_Log(M_Load("embedded"), LOG_LEVEL_ERROR));
    const uint8_t *const pixels =
        GfxRecorder_TexturePixels(Anm_GetTexture(ANM_SLOT_TEXTURE(M_SLOT, 0)));
    CHECK_EQ_INT(pixels[0], 10);
    CHECK_EQ_INT(pixels[1], 20);
    CHECK_EQ_INT(pixels[2], 30);
    CHECK_EQ_INT(pixels[4 + 3], 128);
    CHECK_EQ_INT(pixels[4 * 4], 70);
    CHECK_EQ_INT(pixels[4 * 4 + 3], 0);
    CHECK_EQ_INT(pixels[3 * 4], 0);
    M_End();
}

TEST(reads_each_packed_image_format)
{
    for (int32_t i = 0; i < 5; i++) {
        M_Begin();
        m_Anm->format = i + 1;
        AnmBuilder_SetImage(
            m_Anm, (int16_t)(i + 1), 1, 1, m_FormatPixels[i], m_FormatSizes[i]);
        CHECK(Result_Log(M_Load("formats"), LOG_LEVEL_ERROR));
        const uint8_t *const pixel = GfxRecorder_TexturePixels(
            Anm_GetTexture(ANM_SLOT_TEXTURE(M_SLOT, 0)));
        CHECK(pixel != nullptr);
        if (i == 0) {
            CHECK_EQ_INT(pixel[0], 10);
            CHECK_EQ_INT(pixel[3], 128);
        }
        if (i == 1) {
            CHECK_EQ_INT(pixel[0], 255);
            CHECK_EQ_INT(pixel[2], 255);
            CHECK_EQ_INT(pixel[3], 255);
        }
        if (i == 2) {
            CHECK_EQ_INT(pixel[1], 255);
            CHECK_EQ_INT(pixel[3], 255);
        }
        if (i == 3) {
            CHECK_EQ_INT(pixel[0], 10);
            CHECK_EQ_INT(pixel[3], 255);
        }
        if (i == 4) {
            CHECK_EQ_INT(pixel[0], 85);
            CHECK_EQ_INT(pixel[1], 51);
            CHECK_EQ_INT(pixel[2], 255);
            CHECK_EQ_INT(pixel[3], 170);
        }
        M_End();
    }
}

TEST(sixteen_bit_mode_maps_default_rgba_and_rgb_formats)
{
    for (int32_t i = 0; i < 3; i++) {
        M_Begin();
        SETTINGS settings = *g_Settings;
        settings.color = SETTINGS_COLOR_16;
        Settings_Set(&settings);
        m_Anm->format = i == 2 ? ANM_TEXTURE_RGB8 : i;
        AnmBuilder_SetImage(
            m_Anm, ANM_TEXTURE_RGBA8, 2, 2, m_Pixels, sizeof(m_Pixels));
        CHECK(Result_Log(M_Load("color16"), LOG_LEVEL_ERROR));
        const uint8_t *const pixel = GfxRecorder_TexturePixels(
            Anm_GetTexture(ANM_SLOT_TEXTURE(M_SLOT, 0)));
        CHECK_EQ_INT(pixel[3], 255);
        CHECK_EQ_INT(pixel[4 + 3], i == 2 ? 255 : 136);
        M_End();
    }
}

TEST(render_targets_take_the_logical_screen_size_without_a_renderer)
{
    M_Begin();
    m_Anm->name = "@R0";
    CHECK(Result_Log(M_LoadBuilt("render_target", true), LOG_LEVEL_ERROR));
    const ANM_SPRITE *const sprite = &Anm_GetFile(M_SLOT)->sprites[0];
    CHECK(sprite->texture_width == 640.0f && sprite->texture_height == 480.0f);
    CHECK(sprite->scale_x == 160.0f && sprite->scale_y == 120.0f);
    M_End();
}

TEST(render_targets_use_an_opaque_backbuffer_format)
{
    for (int32_t mode = SETTINGS_COLOR_32; mode <= SETTINGS_COLOR_16; mode++) {
        M_Begin();
        SETTINGS settings = *g_Settings;
        settings.color = mode;
        Settings_Set(&settings);
        m_Anm->name = "@R0";
        m_Anm->format = ANM_TEXTURE_A4R4G4B4;
        CHECK(Result_Log(M_Load("target_format"), LOG_LEVEL_ERROR));
        const uint8_t *const pixels = GfxRecorder_TexturePixels(
            Anm_GetTexture(ANM_SLOT_TEXTURE(M_SLOT, 0)));
        CHECK_EQ_INT(pixels[3], 255);
        M_End();
    }
}

TEST(external_textures_crop_offsets_and_fix_only_transparent_neighbors)
{
    M_Begin();
    CHECK(Result_Log(M_Load("external_setup"), LOG_LEVEL_ERROR));
    m_Anm->width = 2;
    m_Anm->height = 1;
    m_Anm->name = "source.png";
    m_Anm->offset_x = 1;
    M_WritePng("source.png", m_CropPixels, 3, 1);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "external.anm");
    Th11Data_Unmount();
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(M_SLOT, "external.anm"), LOG_LEVEL_ERROR));
    const uint8_t *const out =
        GfxRecorder_TexturePixels(Anm_GetTexture(ANM_SLOT_TEXTURE(M_SLOT, 0)));
    CHECK_EQ_INT(out[0], 100);
    CHECK_EQ_INT(out[4], 100);
    CHECK_EQ_INT(out[5], 60);
    CHECK_EQ_INT(out[6], 20);
    CHECK_EQ_INT(out[7], 0);
    M_End();
}

TEST(external_images_smaller_than_the_destination_keep_transparent_padding)
{
    for (int32_t mode = SETTINGS_COLOR_32; mode <= SETTINGS_COLOR_16; mode++) {
        M_Begin();
        SETTINGS settings = *g_Settings;
        settings.color = mode;
        Settings_Set(&settings);
        CHECK(Result_Log(M_Load("external_padding"), LOG_LEVEL_ERROR));
        m_Anm->height = 2;
        m_Anm->name = "source.png";
        m_Anm->offset_x = 1;
        M_WritePng("source.png", m_SameSizePixels, 2, 1);
        AnmBuilder_WriteFile(&m_Builder, m_Directory, "external.anm");
        Th11Data_Unmount();
        CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
        CHECK(Result_Log(Anm_Load(M_SLOT, "external.anm"), LOG_LEVEL_ERROR));
        const uint8_t *const pixels = GfxRecorder_TexturePixels(
            Anm_GetTexture(ANM_SLOT_TEXTURE(M_SLOT, 0)));
        CHECK_EQ_INT(pixels[0], mode == SETTINGS_COLOR_16 ? 34 : 30);
        CHECK_EQ_INT(pixels[1], mode == SETTINGS_COLOR_16 ? 51 : 50);
        CHECK_EQ_INT(pixels[2], mode == SETTINGS_COLOR_16 ? 68 : 70);
        CHECK_EQ_INT(pixels[3], 255);
        for (int32_t pixel = 1; pixel < 8; pixel++) {
            CHECK_EQ_INT(pixels[pixel * 4 + 3], 0);
        }
        M_End();
    }
}

TEST(external_same_size_images_ignore_crop_offsets)
{
    M_Begin();
    CHECK(Result_Log(M_Load("external_same"), LOG_LEVEL_ERROR));
    m_Anm->width = 2;
    m_Anm->height = 1;
    m_Anm->name = "source.png";
    m_Anm->offset_x = 9;
    M_WritePng("source.png", m_SameSizePixels, 2, 1);
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "external.anm");
    Th11Data_Unmount();
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Anm_Load(M_SLOT, "external.anm"), LOG_LEVEL_ERROR));
    const uint8_t *const out =
        GfxRecorder_TexturePixels(Anm_GetTexture(ANM_SLOT_TEXTURE(M_SLOT, 0)));
    CHECK_EQ_INT(out[0], 90);
    CHECK_EQ_INT(out[4], 30);
    M_End();
}

TEST(rejects_bad_headers_offsets_and_truncated_sections_without_leaking)
{
    for (int32_t mutation = 0; mutation < 9; mutation++) {
        M_Begin();
        size_t size;
        uint8_t *const bytes = AnmBuilder_Build(&m_Builder, &size);
        if (mutation == 0) {
            M_PutU32(bytes, 0, 4);
        }
        if (mutation == 1) {
            bytes[10] = 0;
            bytes[11] = 0;
        }
        if (mutation == 2) {
            M_PutU32(bytes, 36, 1);
        }
        if (mutation == 3) {
            M_PutU32(bytes, 36, (uint32_t)size);
        }
        if (mutation == 4) {
            M_PutU32(bytes, 64, (uint32_t)size - 1);
        }
        if (mutation == 5) {
            M_PutU32(bytes, 72, (uint32_t)size - 1);
        }
        if (mutation == 6) {
            M_PutU32(bytes, 16, (uint32_t)size - 1);
            bytes[size - 1] = 'x';
        }
        if (mutation == 7) {
            bytes[6] = 0xff;
            bytes[7] = 0xff;
        }
        M_CheckFailure("bad_sections", bytes, mutation == 8 ? 20 : size);
        Allocator_Free(&g_HeapAllocator, bytes, size);
    }
}

TEST(rolls_back_preceding_chunks_when_a_later_script_fails)
{
    M_Begin();
    ANM_BUILDER_ANM *const second = AnmBuilder_Add(&m_Builder, 4, 4, "@");
    const int32_t script = AnmBuilder_BeginScript(second, 99);
    const uint32_t jump[] = { 1, 0 };
    AnmBuilder_Instr(second, script, 4, 0, 0, jump, 2);
    AnmBuilder_End(second, script);
    size_t size;
    uint8_t *const bytes = AnmBuilder_Build(&m_Builder, &size);
    M_CheckFailure("late_failure", bytes, size);
    CHECK(Anm_GetTexture(ANM_SLOT_TEXTURE(M_SLOT, 1)) == nullptr);
    Allocator_Free(&g_HeapAllocator, bytes, size);
}

TEST(rejects_bad_instruction_sizes_missing_end_and_invalid_jump_targets)
{
    for (int32_t mutation = 0; mutation < 4; mutation++) {
        M_Begin();
        m_Anm->script_count = 0;
        const int32_t script = AnmBuilder_BeginScript(m_Anm, 0);
        const uint32_t args[2] = { mutation == 2 ? 1 : 0, 0 };
        AnmBuilder_Instr(m_Anm, script, 4, 0, 0, args, 2);
        if (mutation != 3) {
            AnmBuilder_End(m_Anm, script);
        }
        size_t size;
        uint8_t *const bytes = AnmBuilder_Build(&m_Builder, &size);
        const size_t start = M_GetU32(bytes, 72);
        if (mutation == 0) {
            bytes[start + 2] = 6;
        }
        if (mutation == 1) {
            bytes[start + 2] = 52;
        }
        M_CheckFailure("bad_instructions", bytes, size);
        Allocator_Free(&g_HeapAllocator, bytes, size);
    }
}

TEST(rejects_truncated_pixels_and_invalid_formats)
{
    for (int32_t mutation = 0; mutation < 4; mutation++) {
        M_Begin();
        AnmBuilder_SetImage(
            m_Anm, ANM_TEXTURE_RGBA8, 2, 2, m_Pixels, sizeof(m_Pixels));
        size_t size;
        uint8_t *const bytes = AnmBuilder_Build(&m_Builder, &size);
        const size_t image = M_GetU32(bytes, 28);
        if (mutation == 0) {
            bytes[image] = 'x';
        }
        if (mutation == 1) {
            bytes[image + 6] = 9;
        }
        if (mutation == 2) {
            bytes[14] = 9;
        }
        M_CheckFailure("bad_pixels", bytes, mutation == 3 ? size - 1 : size);
        Allocator_Free(&g_HeapAllocator, bytes, size);
    }
}

TEST(retail_anm_batch_1_loads)
{
    M_CheckRetailBatch(0);
}

TEST(retail_anm_batch_2_loads)
{
    M_CheckRetailBatch(1);
}

TEST(retail_anm_batch_3_loads)
{
    M_CheckRetailBatch(2);
}

TEST(retail_anm_batch_4_loads)
{
    M_CheckRetailBatch(3);
}

TEST(retail_anm_batch_5_loads)
{
    M_CheckRetailBatch(4);
}

TEST(retail_anm_batch_6_loads)
{
    M_CheckRetailBatch(5);
}

TEST(retail_anm_batch_7_loads)
{
    M_CheckRetailBatch(6);
}

TEST(retail_anm_batch_8_loads)
{
    M_CheckRetailBatch(7);
}

TEST(retail_anm_batch_9_loads)
{
    M_CheckRetailBatch(8);
}

TEST(retail_anm_batch_10_loads)
{
    M_CheckRetailBatch(9);
}

TEST(retail_anm_batch_11_loads)
{
    M_CheckRetailBatch(10);
}

TEST(retail_anm_batch_12_loads)
{
    M_CheckRetailBatch(11);
}

TEST(retail_anm_batch_13_loads)
{
    M_CheckRetailBatch(12);
}

TEST(retail_anm_batch_14_loads)
{
    M_CheckRetailBatch(13);
}

TEST(retail_anm_batch_15_loads)
{
    M_CheckRetailBatch(14);
}

TEST(retail_anm_batch_16_loads)
{
    M_CheckRetailBatch(15);
}
