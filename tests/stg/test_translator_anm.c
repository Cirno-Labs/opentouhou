#include "tests/stg/anm_builder.h"
#include "tests/test.h"

#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/image.h"
#include "core/io/writer.h"
#include "stg/translator/anm.h"

#include <string.h>

#define M_BGRA8 1
#define M_HEADER_SIZE 64

// Offsets in the file that M_Build writes.
#define M_SPRITE_AT 76
#define M_SCRIPT_AT 96
#define M_NAME_AT 116
#define M_IMAGE_AT 120
#define M_SECOND_AT 144

static const uint8_t m_PieceAtSecond[] = { 0, 0, 0, 0, 3, 2, 1, 4 };

static const uint8_t m_EmbeddedFilePixels[] = { 3, 2, 1, 4, 30, 20, 10, 255 };

static const uint8_t m_TwoPiecePixels[] = { 3, 2, 1, 4, 3, 2, 1, 4 };

static const ANM_BUILDER_SPRITE m_SevenSprites[] = {
    { 0, 0, 1, 1 }, { 0, 0, 1, 1 }, { 0, 0, 1, 1 }, { 0, 0, 1, 1 },
    { 0, 0, 1, 1 }, { 0, 0, 1, 1 }, { 0, 0, 1, 1 },
};

static const uint8_t m_LegacyPixel[] = { 1, 2, 3, 4 };

static const uint32_t m_PieceVersions[] = { 2, 7 };

static void M_WriteU16(uint8_t *const at, const uint16_t value)
{
    at[0] = (uint8_t)value;
    at[1] = (uint8_t)(value >> 8);
}

static void M_WriteU32(uint8_t *const at, const uint32_t value)
{
    for (int32_t i = 0; i < 4; i++) {
        at[i] = (uint8_t)(value >> (i * 8));
    }
}

static void M_WriteVersion7Header(
    uint8_t *const entry, const uint16_t sprites, const uint16_t scripts,
    const uint32_t name, const uint32_t image, const uint32_t next)
{
    memset(entry, 0, M_HEADER_SIZE);
    M_WriteU32(entry, 7);
    M_WriteU16(entry + 4, sprites);
    M_WriteU16(entry + 6, scripts);
    M_WriteU16(entry + 8, 0x1234);
    M_WriteU16(entry + 10, 2);
    M_WriteU16(entry + 12, 1);
    M_WriteU16(entry + 14, M_BGRA8);
    M_WriteU32(entry + 16, name);
    M_WriteU32(entry + 24, 0x11223344);
    M_WriteU32(entry + 28, image);
    entry[32] = image != 0;
    entry[33] = 0xab;
    entry[34] = 0xcd;
    entry[35] = 0xef;
    M_WriteU32(entry + 36, next);
    M_WriteU32(entry + 40, 0x55667788);
    M_WriteU32(entry + 48, 0x99aabbcc);
    M_WriteU32(entry + 56, 0xddeeff00);
}

// Writes an ANM file of two entries of version. The first has a sprite at
// (1, 2, 3, 4), a script of a wait of 7 frames then the end, and a 2 x 1
// BGRA8 image. The second has only one sprite, at (5, 6, 7, 8).
static uint8_t *M_Build(const uint32_t version, size_t *const size)
{
    if (version == 7) {
        uint8_t *bytes = M_Build(4, size);
        bytes = Mem_Realloc(bytes, *size + 2);
        M_WriteVersion7Header(bytes, 1, 1, M_NAME_AT, M_IMAGE_AT, M_SECOND_AT);
        M_WriteVersion7Header(
            bytes + M_SECOND_AT, 1, 0, (uint32_t)(*size - M_SECOND_AT), 0, 0);
        bytes[(*size)++] = '@';
        bytes[(*size)++] = '\0';
        return bytes;
    }
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    const uint32_t first[16] = {
        1,
        1,
        0,
        2,
        1,
        M_BGRA8,
        0,
        M_NAME_AT,
        0,
        0,
        version,
        0,
        version != 0 ? M_IMAGE_AT : 0,
        1,
        M_SECOND_AT,
        0,
    };
    for (int32_t i = 0; i < 16; i++) {
        Writer_WriteU32(&writer, first[i]);
    }
    Writer_WriteU32(&writer, M_SPRITE_AT);
    Writer_WriteU32(&writer, 0);
    Writer_WriteU32(&writer, M_SCRIPT_AT);
    Writer_WriteU32(&writer, 0);
    const float rect[4] = { 1, 2, 3, 4 };
    Writer_WriteBytes(&writer, rect, sizeof(rect));
    if (version == 0) {
        // A wait: time, opcode, argument size, one argument, then the end.
        const uint8_t script[] = { 0, 0, 5, 4, 7, 0, 0, 0, 0, 0, 0, 0 };
        Writer_WriteBytes(&writer, script, sizeof(script));
        Writer_WriteBytes(&writer, (const uint8_t[8]) {}, 8);
    } else {
        // The end's size field says 0, as in some of the games' files.
        const uint8_t script[] = {
            5, 0, 12, 0, 0, 0, 0, 0, 7, 0, 0, 0, 0xff, 0xff, 0, 0, 0, 0, 0, 0,
        };
        Writer_WriteBytes(&writer, script, sizeof(script));
    }
    Writer_WriteBytes(&writer, "a\0\0", 4);
    Writer_WriteBytes(&writer, "THTX", 4);
    Writer_WriteU16(&writer, 0);
    Writer_WriteU16(&writer, M_BGRA8);
    Writer_WriteU16(&writer, 2);
    Writer_WriteU16(&writer, 1);
    Writer_WriteU32(&writer, 8);
    Writer_WriteBytes(&writer, (const uint8_t[8]) {}, 8);
    const uint32_t second[16] = { 1, 0, 0, 2, 1, M_BGRA8, 0, 0, 0, 0, version };
    for (int32_t i = 0; i < 16; i++) {
        Writer_WriteU32(&writer, second[i]);
    }
    Writer_WriteU32(&writer, M_HEADER_SIZE + 4);
    const float other[5] = { 0, 5, 6, 7, 8 };
    Writer_WriteBytes(&writer, other, sizeof(other));
    uint8_t *const bytes = Writer_TakeBuffer(&writer, size);
    Result_Ignore(Writer_Close(&writer));
    return bytes;
}

static uint32_t M_U32(const uint8_t *const at)
{
    uint32_t value;
    memcpy(&value, at, sizeof(value));
    return value;
}

static float M_F32(const uint8_t *const at)
{
    float value;
    memcpy(&value, at, sizeof(value));
    return value;
}

// Opens anm/a.png, 3 x 1 white pixels; the entry's file a, 2 x 1 opaque
// pixels of 10, 20, 30; or anm/p.png, one pixel of 1, 2, 3 and alpha 4.
static RESULT M_OpenPicture(
    [[maybe_unused]] void *const user, const char *const path, IMAGE *const out)
{
    if (strcmp(path, "missing.png") == 0) {
        return FAIL("missing picture");
    }
    if (strcmp(path, "a") == 0) {
        *out = Image_Create(2, 1, &g_HeapAllocator);
        const uint8_t pixels[8] = { 10, 20, 30, 255, 10, 20, 30, 255 };
        memcpy(out->pixels, pixels, sizeof(pixels));
        return OK;
    }
    if (strcmp(path, "anm/p.png") == 0) {
        *out = Image_Create(1, 1, &g_HeapAllocator);
        const uint8_t pixel[4] = { 1, 2, 3, 4 };
        memcpy(out->pixels, pixel, sizeof(pixel));
        return OK;
    }
    CHECK_EQ_STR(path, "anm/a.png");
    *out = Image_Create(3, 1, &g_HeapAllocator);
    memset(out->pixels, 0xff, 12);
    return OK;
}

// Applies text to the file of version and returns the result.
static uint8_t *M_Apply(
    const uint32_t version, const char *const text, size_t *const size)
{
    size_t anm_size = 0;
    uint8_t *const anm = M_Build(version, &anm_size);
    TRANSLATOR_ANM *const edit = TranslatorAnm_Create();
    TranslatorAnm_Read(edit, text, strlen(text), "anm/test.toml");
    uint8_t *out = nullptr;
    const RESULT result = TranslatorAnm_Apply(
        edit, anm, anm_size, M_OpenPicture, nullptr, &out, size);
    CHECK(Result_Log(result, LOG_LEVEL_ERROR));
    TranslatorAnm_Free(edit);
    Mem_Free(anm);
    return out;
}

TEST(no_edit_keeps_the_file)
{
    size_t size = 0;
    uint8_t *const anm = M_Build(2, &size);
    size_t out_size = 0;
    uint8_t *const out = M_Apply(2, "", &out_size);
    CHECK_EQ_INT(out_size, size);
    CHECK(memcmp(out, anm, size) == 0);
    Mem_Free(out);
    Mem_Free(anm);
}

TEST(sprites_are_counted_across_entries)
{
    size_t size = 0;
    uint8_t *const out =
        M_Apply(2, "[sprites]\n1 = [10, 20.5, 30, 40]\n", &size);
    CHECK(M_F32(out + M_SPRITE_AT + 4) == 1.0f);
    CHECK(M_F32(out + M_SECOND_AT + M_HEADER_SIZE + 8) == 10.0f);
    CHECK(M_F32(out + M_SECOND_AT + M_HEADER_SIZE + 12) == 20.5f);
    Mem_Free(out);
}

TEST(arguments_of_the_same_size_are_written_in_place)
{
    size_t size = 0;
    uint8_t *const out = M_Apply(2, "[scripts]\n\"0.0\" = [-0.5]\n", &size);
    CHECK_EQ_INT(M_U32(out + M_HEADER_SIZE + 8), M_SCRIPT_AT);
    CHECK(M_F32(out + M_SCRIPT_AT + 8) == -0.5f);
    Mem_Free(out);
}

TEST(a_longer_script_moves_to_the_end_of_its_entry)
{
    size_t size = 0;
    const char *const text =
        "[scripts]\n"
        "\"0.0\" = {time = 3, op = 9, args = [1, 2]}\n";
    uint8_t *const out = M_Apply(2, text, &size);
    const uint32_t moved = M_SECOND_AT;
    const uint32_t second = moved + 16 + 8;
    CHECK_EQ_INT(M_U32(out + M_HEADER_SIZE + 8), moved);
    CHECK_EQ_INT(M_U32(out + 56), second);
    CHECK_EQ_INT(out[moved], 9);
    CHECK_EQ_INT(out[moved + 2], 16);
    CHECK_EQ_INT(out[moved + 4], 3);
    CHECK_EQ_INT(M_U32(out + moved + 12), 2);
    CHECK_EQ_INT(M_U32(out + moved + 16) & 0xffff, 0xffff);
    CHECK(M_F32(out + second + M_HEADER_SIZE + 8) == 5.0f);
    Mem_Free(out);
}

TEST(an_instruction_keeps_the_fields_an_edit_leaves_out)
{
    size_t size = 0;
    uint8_t *const out = M_Apply(2, "[scripts]\n\"0.0\" = {time = 3}\n", &size);
    CHECK_EQ_INT(M_U32(out + M_HEADER_SIZE + 8), M_SCRIPT_AT);
    CHECK_EQ_INT(out[M_SCRIPT_AT], 5);
    CHECK_EQ_INT(out[M_SCRIPT_AT + 2], 12);
    CHECK_EQ_INT(out[M_SCRIPT_AT + 4], 3);
    CHECK_EQ_INT(M_U32(out + M_SCRIPT_AT + 8), 7);
    Mem_Free(out);
}

TEST(an_end_keeps_its_size)
{
    size_t size = 0;
    uint8_t *const out = M_Apply(2, "[scripts]\n\"0.1\" = {time = 5}\n", &size);
    CHECK_EQ_INT(M_U32(out + M_HEADER_SIZE + 8), M_SCRIPT_AT);
    CHECK_EQ_INT(out[M_SCRIPT_AT + 12], 0xff);
    CHECK_EQ_INT(out[M_SCRIPT_AT + 16], 5);
    Mem_Free(out);
}

TEST(empty_args_drop_the_arguments)
{
    size_t size = 0;
    uint8_t *const out =
        M_Apply(0, "[scripts]\n\"0.0\" = {args = []}\n", &size);
    const uint32_t moved = M_U32(out + M_HEADER_SIZE + 8);
    CHECK_EQ_INT(moved, M_SECOND_AT);
    CHECK_EQ_INT(out[moved + 2], 5);
    CHECK_EQ_INT(out[moved + 3], 0);
    Mem_Free(out);
}

TEST(an_instruction_can_be_deleted_and_added)
{
    size_t size = 0;
    const char *const text =
        "[scripts]\n"
        "\"0.0\" = false\n"
        "\"0.2\" = {time = 5, op = 15}\n";
    uint8_t *const out = M_Apply(0, text, &size);
    const uint32_t moved = M_U32(out + M_HEADER_SIZE + 8);
    CHECK_EQ_INT(moved, M_SECOND_AT);
    CHECK_EQ_INT(out[moved + 2], 0);
    CHECK_EQ_INT(out[moved + 4], 5);
    CHECK_EQ_INT(out[moved + 6], 15);
    Mem_Free(out);
}

TEST(a_picture_replaces_the_image_at_its_size)
{
    size_t size = 0;
    const char *const text =
        "[images]\n"
        "0 = {width = 4, height = 2, path = \"anm/a.png\"}\n";
    uint8_t *const out = M_Apply(2, text, &size);
    CHECK_EQ_INT(M_U32(out + 12), 4);
    CHECK_EQ_INT(M_U32(out + 16), 2);
    const uint32_t image = M_U32(out + 48);
    CHECK_EQ_INT(image, M_SECOND_AT);
    CHECK(memcmp(out + image, "THTX", 4) == 0);
    CHECK_EQ_INT(out[image + 8], 3);
    CHECK_EQ_INT(M_U32(out + image + 12), 12);
    CHECK_EQ_INT(out[image + 16 + 11], 0xff);
    CHECK_EQ_INT(M_U32(out + 56), image + 16 + 12);
    Mem_Free(out);
}

TEST(a_piece_is_written_over_the_image_as_it_is)
{
    size_t size = 0;
    const char *const text = "[pieces]\n0 = [{path = \"anm/p.png\", x = 1}]\n";
    uint8_t *const out = M_Apply(2, text, &size);
    const uint8_t pixels[8] = { 0, 0, 0, 0, 3, 2, 1, 4 };
    CHECK(memcmp(out + M_IMAGE_AT + 16, pixels, sizeof(pixels)) == 0);
    Mem_Free(out);
}

TEST(a_piece_over_files_embeds_their_image)
{
    size_t size = 0;
    const char *const text = "[pieces]\n0 = [{path = \"anm/p.png\"}]\n";
    uint8_t *const out = M_Apply(0, text, &size);
    const uint32_t image = M_U32(out + 48);
    CHECK_EQ_INT(image, M_SECOND_AT);
    CHECK_EQ_INT(out[52], 1);
    CHECK(memcmp(out + image, "THTX", 4) == 0);
    CHECK_EQ_INT(out[image + 6], M_BGRA8);
    CHECK_EQ_INT(out[image + 8], 2);
    CHECK_EQ_INT(out[image + 10], 1);
    const uint8_t pixels[8] = { 3, 2, 1, 4, 30, 20, 10, 255 };
    CHECK(memcmp(out + image + 16, pixels, sizeof(pixels)) == 0);
    CHECK_EQ_INT(M_U32(out + 56), image + 16 + 8);
    Mem_Free(out);
}

TEST(pieces_of_every_file_are_laid)
{
    size_t anm_size = 0;
    uint8_t *const anm = M_Build(2, &anm_size);
    TRANSLATOR_ANM *const edit = TranslatorAnm_Create();
    const char *const lower = "[pieces]\n0 = [{path = \"anm/p.png\"}]\n";
    const char *const upper = "[pieces]\n0 = [{path = \"anm/p.png\", x = 1}]\n";
    TranslatorAnm_Read(edit, lower, strlen(lower), "lower.toml");
    TranslatorAnm_Read(edit, upper, strlen(upper), "upper.toml");
    uint8_t *out = nullptr;
    size_t size = 0;
    const RESULT result = TranslatorAnm_Apply(
        edit, anm, anm_size, M_OpenPicture, nullptr, &out, &size);
    CHECK(Result_Log(result, LOG_LEVEL_ERROR));
    const uint8_t pixels[8] = { 3, 2, 1, 4, 3, 2, 1, 4 };
    CHECK(memcmp(out + M_IMAGE_AT + 16, pixels, sizeof(pixels)) == 0);
    TranslatorAnm_Free(edit);
    Mem_Free(anm);
    Mem_Free(out);
}

TEST(a_later_file_replaces_the_edits_of_the_same_unit)
{
    size_t anm_size = 0;
    uint8_t *const anm = M_Build(2, &anm_size);
    TRANSLATOR_ANM *const edit = TranslatorAnm_Create();
    const char *const lower =
        "[sprites]\n0 = [9, 9, 9, 9]\n[scripts]\n\"0.0\" = {time = 3}\n";
    const char *const upper =
        "[sprites]\n0 = [2, 2, 2, 2]\n[scripts]\n\"0.0\" = [8]\n";
    TranslatorAnm_Read(edit, lower, strlen(lower), "lower.toml");
    TranslatorAnm_Read(edit, upper, strlen(upper), "upper.toml");
    CHECK(!TranslatorAnm_IsEmpty(edit));
    uint8_t *out = nullptr;
    size_t size = 0;
    const RESULT result = TranslatorAnm_Apply(
        edit, anm, anm_size, M_OpenPicture, nullptr, &out, &size);
    CHECK(Result_Log(result, LOG_LEVEL_ERROR));
    CHECK(M_F32(out + M_SPRITE_AT + 4) == 2.0f);
    CHECK_EQ_INT(out[M_SCRIPT_AT + 4], 3);
    CHECK_EQ_INT(M_U32(out + M_SCRIPT_AT + 8), 8);
    TranslatorAnm_Free(edit);
    Mem_Free(anm);
    Mem_Free(out);
}

TEST(bad_edits_are_skipped)
{
    TRANSLATOR_ANM *const edit = TranslatorAnm_Create();
    const char *const text =
        "[sprites]\n0 = [1, 2]\nx = [1, 2, 3, 4]\n"
        "[scripts]\n\"0.0\" = true\n\"0.1\" = {time = 1.5, wait = 1}\n"
        "[other]\na = 1\n";
    TranslatorAnm_Read(edit, text, strlen(text), "bad.toml");
    CHECK(TranslatorAnm_IsEmpty(edit));
    TranslatorAnm_Free(edit);
}

TEST(a_file_cut_short_fails)
{
    size_t size = 0;
    uint8_t *const anm = M_Build(2, &size);
    TRANSLATOR_ANM *const edit = TranslatorAnm_Create();
    uint8_t *out = nullptr;
    size_t out_size = 0;
    const RESULT result = TranslatorAnm_Apply(
        edit, anm, 40, M_OpenPicture, nullptr, &out, &out_size);
    CHECK(!Result_Log(result, LOG_LEVEL_DEBUG));
    TranslatorAnm_Free(edit);
    Mem_Free(anm);
}

TEST(version_7_without_edits_keeps_every_byte)
{
    size_t size = 0;
    uint8_t *const anm = M_Build(7, &size);
    size_t out_size = 0;
    uint8_t *const out = M_Apply(7, "", &out_size);
    CHECK_EQ_INT(out_size, size);
    CHECK(memcmp(out, anm, size) == 0);
    Mem_Free(out);
    Mem_Free(anm);
}

TEST(version_7_sprites_are_numbered_across_entries)
{
    size_t size = 0;
    uint8_t *const out =
        M_Apply(7, "[sprites]\n1 = [10, 20.5, 30, 40]\n", &size);
    CHECK(M_F32(out + M_SPRITE_AT + 4) == 1.0f);
    const size_t second = M_U32(out + 36);
    CHECK(M_F32(out + second + M_HEADER_SIZE + 8) == 10.0f);
    CHECK(M_F32(out + second + M_HEADER_SIZE + 12) == 20.5f);
    CHECK_EQ_INT(M_U32(out + 56), 0xddeeff00);
    Mem_Free(out);
}

TEST(version_7_instructions_keep_their_mask_and_argument_bits)
{
    size_t size = 0;
    uint8_t *const out = M_Apply(
        7, "[scripts]\n\"0.0\" = {time = -3, mask = 4660, args = [-0.5]}\n",
        &size);
    CHECK_EQ_INT(M_U32(out + M_HEADER_SIZE + 8), M_SCRIPT_AT);
    CHECK_EQ_INT(out[M_SCRIPT_AT], 5);
    CHECK_EQ_INT(out[M_SCRIPT_AT + 4], 0xfd);
    CHECK_EQ_INT(out[M_SCRIPT_AT + 5], 0xff);
    CHECK_EQ_INT(out[M_SCRIPT_AT + 6], 0x34);
    CHECK_EQ_INT(out[M_SCRIPT_AT + 7], 0x12);
    CHECK_EQ_INT(M_U32(out + M_SCRIPT_AT + 8), 0xbf000000);
    Mem_Free(out);
}

TEST(version_7_relinks_entries_after_a_script_grows)
{
    size_t size = 0;
    uint8_t *const out = M_Apply(
        7, "[scripts]\n\"0.0\" = {time = 3, op = 9, args = [1, 2]}\n", &size);
    CHECK_EQ_INT(M_U32(out + M_HEADER_SIZE + 8), M_SECOND_AT);
    CHECK_EQ_INT(M_U32(out + 36), M_SECOND_AT + 24);
    CHECK_EQ_INT(M_U32(out + 56), 0xddeeff00);
    CHECK_EQ_INT(out[M_SECOND_AT], 9);
    CHECK_EQ_INT(out[M_SECOND_AT + 2], 16);
    CHECK_EQ_INT(M_U32(out + M_SECOND_AT + 12), 2);
    CHECK_EQ_INT(M_U32(out + M_SECOND_AT + 16) & 0xffff, 0xffff);
    CHECK(M_F32(out + M_SECOND_AT + 24 + M_HEADER_SIZE + 8) == 5.0f);
    Mem_Free(out);
}

TEST(version_7_can_replace_the_script_with_added_instructions)
{
    size_t size = 0;
    uint8_t *const out = M_Apply(
        7,
        "[scripts]\n\"0.0\" = false\n\"0.1\" = false\n"
        "\"0.2\" = {time = 2, op = 1, args = [9]}\n"
        "\"0.3\" = {op = -1, args = []}\n",
        &size);
    const uint32_t script = M_U32(out + M_HEADER_SIZE + 8);
    CHECK_EQ_INT(out[script], 1);
    CHECK_EQ_INT(out[script + 4], 2);
    CHECK_EQ_INT(M_U32(out + script + 8), 9);
    CHECK_EQ_INT(M_U32(out + script + 12) & 0xffff, 0xffff);
    Mem_Free(out);
}

TEST(version_7_dimensions_do_not_overwrite_adjacent_fields)
{
    size_t size = 0;
    uint8_t *const out =
        M_Apply(7, "[images]\n0 = {width = 65535, height = 65535}\n", &size);
    CHECK_EQ_INT(out[10], 0xff);
    CHECK_EQ_INT(out[11], 0xff);
    CHECK_EQ_INT(out[12], 0xff);
    CHECK_EQ_INT(out[13], 0xff);
    CHECK_EQ_INT(out[8], 0x34);
    CHECK_EQ_INT(out[9], 0x12);
    CHECK_EQ_INT(out[14], M_BGRA8);
    CHECK_EQ_INT(M_U32(out + 16), M_NAME_AT);
    CHECK_EQ_INT(M_U32(out + 24), 0x11223344);
    CHECK_EQ_INT(M_U32(out + 40), 0x55667788);
    Mem_Free(out);
}

TEST(version_7_warns_and_keeps_dimensions_that_do_not_fit)
{
    size_t size = 0;
    uint8_t *out =
        M_Apply(7, "[images]\n0 = {width = 65536, height = 3}\n", &size);
    CHECK_EQ_INT(out[10], 2);
    CHECK_EQ_INT(out[12], 3);
    CHECK_EQ_INT(out[14], M_BGRA8);
    Mem_Free(out);
    out = M_Apply(7, "[images]\n0 = {width = 1}\n", &size);
    CHECK_EQ_INT(out[10], 2);
    CHECK_EQ_INT(out[12], 1);
    CHECK_EQ_INT(M_U32(out + 28), M_IMAGE_AT);
    Mem_Free(out);
}

TEST(version_7_replaces_embedded_images_without_changing_their_format)
{
    size_t size = 0;
    uint8_t *const out = M_Apply(
        7, "[images]\n0 = {width = 4, height = 2, path = \"anm/a.png\"}\n",
        &size);
    CHECK_EQ_INT(out[10], 4);
    CHECK_EQ_INT(out[12], 2);
    CHECK_EQ_INT(out[14], M_BGRA8);
    const uint32_t image = M_U32(out + 28);
    CHECK_EQ_INT(image, M_SECOND_AT);
    CHECK(memcmp(out + image, "THTX", 4) == 0);
    CHECK_EQ_INT(out[image + 6], M_BGRA8);
    CHECK_EQ_INT(out[image + 8], 3);
    CHECK_EQ_INT(M_U32(out + image + 12), 12);
    CHECK_EQ_INT(M_U32(out + 36), image + 28);
    CHECK_EQ_INT(M_U32(out + 48), 0x99aabbcc);
    Mem_Free(out);
}

TEST(version_7_skips_an_image_that_would_not_fit_the_texture)
{
    size_t size = 0;
    uint8_t *out = M_Apply(7, "[images]\n0 = {path = \"anm/a.png\"}\n", &size);
    CHECK_EQ_INT(M_U32(out + 28), M_IMAGE_AT);
    CHECK_EQ_INT(M_U32(out + 36), M_SECOND_AT);
    CHECK_EQ_INT(size, M_SECOND_AT + 90);
    Mem_Free(out);
    out = M_Apply(
        7, "[images]\n0 = {width = 1, path = \"missing.png\"}\n", &size);
    CHECK_EQ_INT(out[10], 2);
    CHECK_EQ_INT(M_U32(out + 28), M_IMAGE_AT);
    Mem_Free(out);
}

TEST(version_7_pieces_use_the_packed_image_offset)
{
    size_t size = 0;
    uint8_t *const out =
        M_Apply(7, "[pieces]\n0 = [{path = \"anm/p.png\", x = 1}]\n", &size);
    CHECK(
        memcmp(out + M_IMAGE_AT + 16, m_PieceAtSecond, sizeof(m_PieceAtSecond))
        == 0);
    CHECK_EQ_INT(out[33], 0xab);
    CHECK_EQ_INT(out[34], 0xcd);
    CHECK_EQ_INT(out[35], 0xef);
    Mem_Free(out);
}

TEST(version_7_pieces_embed_external_files_and_skip_render_targets)
{
    size_t size = 0;
    uint8_t *const anm = M_Build(7, &size);
    anm[32] = 0;
    M_WriteU32(anm + 28, UINT32_MAX);
    TRANSLATOR_ANM *const edit = TranslatorAnm_Create();
    const char *const text = "[pieces]\n0 = [{path = \"anm/p.png\"}]\n";
    TranslatorAnm_Read(edit, text, strlen(text), "anm/test.toml");
    size_t out_size = 0;
    uint8_t *out = nullptr;
    CHECK(Result_Log(
        TranslatorAnm_Apply(
            edit, anm, size, M_OpenPicture, nullptr, &out, &out_size),
        LOG_LEVEL_ERROR));
    CHECK_EQ_INT(out[32], 1);
    CHECK_EQ_INT(out[33], 0xab);
    CHECK_EQ_INT(M_U32(out + 28), M_SECOND_AT);
    CHECK(
        memcmp(
            out + M_SECOND_AT + 16, m_EmbeddedFilePixels,
            sizeof(m_EmbeddedFilePixels))
        == 0);
    Mem_Free(out);
    memcpy(anm + M_NAME_AT, "@R\0", 3);
    CHECK(Result_Log(
        TranslatorAnm_Apply(
            edit, anm, size, M_OpenPicture, nullptr, &out, &out_size),
        LOG_LEVEL_ERROR));
    CHECK_EQ_INT(out_size, size);
    CHECK(memcmp(out, anm, size) == 0);
    Mem_Free(out);
    Mem_Free(anm);
    TranslatorAnm_Free(edit);
}

TEST(version_7_rejects_bad_tables_scripts_images_and_chain_boundaries)
{
    for (int32_t mutation = 0; mutation < 12; mutation++) {
        size_t size = 0;
        uint8_t *const anm = M_Build(7, &size);
        if (mutation == 1) {
            M_WriteU32(anm + 36, 1);
        }
        if (mutation == 2) {
            M_WriteU32(anm + 36, UINT32_MAX);
        }
        if (mutation == 3) {
            M_WriteU16(anm + 6, UINT16_MAX);
        }
        if (mutation == 4) {
            M_WriteU32(anm + M_HEADER_SIZE, M_SECOND_AT);
        }
        if (mutation == 5) {
            M_WriteU32(anm + M_HEADER_SIZE + 8, UINT32_MAX);
        }
        if (mutation == 6) {
            M_WriteU16(anm + M_SCRIPT_AT + 2, 4);
        }
        if (mutation == 7) {
            M_WriteU32(anm + 28, M_SECOND_AT);
        }
        if (mutation == 8) {
            M_WriteU32(anm + M_IMAGE_AT + 12, UINT32_MAX);
        }
        if (mutation == 9) {
            anm[M_IMAGE_AT] = 'x';
        }
        if (mutation == 10) {
            M_WriteU32(anm + 28, 0);
        }
        if (mutation == 11) {
            M_WriteU16(anm + 14, 6);
        }
        TRANSLATOR_ANM *const edit = TranslatorAnm_Create();
        uint8_t *out = nullptr;
        size_t out_size = 0;
        CHECK(!Result_Log(
            TranslatorAnm_Apply(
                edit, anm, mutation == 0 ? 63 : size, M_OpenPicture, nullptr,
                &out, &out_size),
            LOG_LEVEL_DEBUG));
        CHECK(out == nullptr);
        TranslatorAnm_Free(edit);
        Mem_Free(anm);
    }
}

TEST(version_7_merges_fields_and_pieces_from_each_translation_layer)
{
    size_t size = 0;
    uint8_t *const anm = M_Build(7, &size);
    TRANSLATOR_ANM *const edit = TranslatorAnm_Create();
    const char *const lower =
        "[scripts]\n\"0.0\" = {time = 3}\n"
        "[pieces]\n0 = [{path = \"anm/p.png\"}]\n";
    const char *const upper =
        "[scripts]\n\"0.0\" = {args = [8]}\n"
        "[pieces]\n0 = [{path = \"anm/p.png\", x = 1}]\n";
    TranslatorAnm_Read(edit, lower, strlen(lower), "lower.toml");
    TranslatorAnm_Read(edit, upper, strlen(upper), "upper.toml");
    uint8_t *out = nullptr;
    size_t out_size = 0;
    CHECK(Result_Log(
        TranslatorAnm_Apply(
            edit, anm, size, M_OpenPicture, nullptr, &out, &out_size),
        LOG_LEVEL_ERROR));
    CHECK_EQ_INT(out[M_SCRIPT_AT + 4], 3);
    CHECK_EQ_INT(M_U32(out + M_SCRIPT_AT + 8), 8);
    CHECK(
        memcmp(
            out + M_IMAGE_AT + 16, m_TwoPiecePixels, sizeof(m_TwoPiecePixels))
        == 0);
    Mem_Free(out);
    Mem_Free(anm);
    TranslatorAnm_Free(edit);
}

TEST(version_7_warns_about_unknown_units_and_keeps_their_source)
{
    size_t size = 0;
    uint8_t *const source = M_Build(7, &size);
    size_t out_size = 0;
    uint8_t *const out = M_Apply(
        7,
        "[sprites]\n999 = [1, 2, 3, 4]\n"
        "[scripts]\n\"999.0\" = {time = 8}\n"
        "[images]\n999 = {width = 8}\n"
        "[pieces]\n999 = [{path = \"anm/p.png\"}]\n",
        &out_size);
    CHECK_EQ_INT(out_size, size);
    CHECK(memcmp(out, source, size) == 0);
    Mem_Free(out);
    Mem_Free(source);
}

TEST(a_legacy_file_with_seven_sprites_keeps_its_header_layout)
{
    const ANM_BUILDER_ENTRY entry = {
        m_SevenSprites,        7, "legacy.png", M_BGRA8, 1, 1, m_LegacyPixel,
        sizeof(m_LegacyPixel),
    };
    size_t size = 0;
    uint8_t *const anm = AnmBuilder_Build(&entry, 1, &size);
    TRANSLATOR_ANM *const edit = TranslatorAnm_Create();
    const char *const text = "[sprites]\n6 = [9, 8, 7, 6]\n";
    TranslatorAnm_Read(edit, text, strlen(text), "anm/test.toml");
    uint8_t *out = nullptr;
    size_t out_size = 0;
    CHECK(Result_Log(
        TranslatorAnm_Apply(
            edit, anm, size, M_OpenPicture, nullptr, &out, &out_size),
        LOG_LEVEL_ERROR));
    CHECK_EQ_INT(M_U32(out), 7);
    CHECK_EQ_INT(M_U32(out + 40), 2);
    const size_t last = M_HEADER_SIZE + 7 * 4 + 6 * 20;
    CHECK(M_F32(out + last + 4) == 9.0f);
    CHECK(M_F32(out + last + 8) == 8.0f);
    CHECK_EQ_INT(out_size, size);
    Mem_Free(out);
    Mem_Free(anm);
    TranslatorAnm_Free(edit);
}

TEST(mixed_header_layouts_keep_each_entry_s_own_link)
{
    size_t size = 0;
    uint8_t *const anm = M_Build(7, &size);
    size_t legacy_size = 0;
    uint8_t *const legacy = M_Build(4, &legacy_size);
    memcpy(anm + M_SECOND_AT, legacy + M_SECOND_AT, legacy_size - M_SECOND_AT);
    Mem_Free(legacy);
    TRANSLATOR_ANM *const edit = TranslatorAnm_Create();
    const char *const text =
        "[sprites]\n1 = [9, 8, 7, 6]\n"
        "[scripts]\n\"0.0\" = {args = [1, 2]}\n";
    TranslatorAnm_Read(edit, text, strlen(text), "anm/test.toml");
    uint8_t *out = nullptr;
    size_t out_size = 0;
    CHECK(Result_Log(
        TranslatorAnm_Apply(
            edit, anm, size, M_OpenPicture, nullptr, &out, &out_size),
        LOG_LEVEL_ERROR));
    const size_t second = M_U32(out + 36);
    CHECK_EQ_INT(second, M_SECOND_AT + 24);
    CHECK_EQ_INT(M_U32(out + 56), 0xddeeff00);
    CHECK_EQ_INT(M_U32(out + second + 40), 4);
    CHECK_EQ_INT(M_U32(out + second + 56), 0);
    CHECK(M_F32(out + second + M_HEADER_SIZE + 8) == 9.0f);
    Mem_Free(out);
    Mem_Free(anm);
    TranslatorAnm_Free(edit);
}

TEST(pieces_far_outside_an_image_do_not_overflow_their_bounds)
{
    const char *const text =
        "[pieces]\n0 = ["
        "{path = \"anm/p.png\", x = 2147483647},"
        "{path = \"anm/p.png\", y = 2147483647}]\n";
    for (size_t i = 0; i < ARRAY_SIZE(m_PieceVersions); i++) {
        size_t size = 0;
        uint8_t *const original = M_Build(m_PieceVersions[i], &size);
        size_t out_size = 0;
        uint8_t *const out = M_Apply(m_PieceVersions[i], text, &out_size);
        CHECK_EQ_INT(out_size, size);
        CHECK(memcmp(out, original, size) == 0);
        Mem_Free(out);
        Mem_Free(original);
    }
}
