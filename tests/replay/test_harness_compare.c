#include "replay/harness/compare.h"
#include "tests/harness_game.h"
#include "tests/test.h"
#include "tests/test_dir.h"

#include "core/base/memory.h"
#include "core/image.h"
#include "core/io/file.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <string.h>

#define M_ARENA_SIZE (1024 * 1024)

// Holds the rows that a comparison expects, read from memory of arena.
typedef struct {
    READER reader;
    STATE_READER *state;
} M_EXPECTED;

// Reads the rows { 1, 2, 3, 4 } at frame 0 and { 5, 2, 3, 4 } at frame
// 1, the second the last of its chunk and so a check, into out.
static void M_Expect(ARENA *const arena, M_EXPECTED *const out)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, Arena_Allocator(arena), nullptr);
    STATE_WRITER *const state = State_OpenWriter(&writer, &g_TestGame);
    State_WriteRow(state, 0, (const uint32_t[]) { 1, 2, 3, 4 });
    State_WriteRow(state, 1, (const uint32_t[]) { 5, 2, 3, 4 });
    CHECK(Result_Ignore(State_CloseWriter(state)));
    size_t size;
    const uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    Reader_OpenBuffer(&out->reader, bytes, size, "state.bin");
    out->state = State_OpenReader(&out->reader, &g_TestGame, 2);
}

static void M_Close(M_EXPECTED *const expected)
{
    CHECK(Result_Ignore(State_CloseReader(expected->state)));
    Reader_Close(&expected->reader);
}

TEST(equal_rows_match)
{
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    M_EXPECTED expected;
    M_Expect(&arena, &expected);
    STATE_COMPARE *const compare =
        Compare_OpenState(expected.state, &g_TestGame, &arena);
    Compare_StateRow(compare, 0, (const uint32_t[]) { 1, 2, 3, 4 });
    Compare_StateRow(compare, 1, (const uint32_t[]) { 5, 2, 3, 4 });
    STATE_DIFF diff;
    Compare_CloseState(compare, &diff);
    M_Close(&expected);
    CHECK_EQ_INT(diff.rows, 2);
    CHECK(!diff.differs);
    Arena_Free(&arena);
}

TEST(the_first_difference_keeps_both_rows)
{
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    M_EXPECTED expected;
    M_Expect(&arena, &expected);
    STATE_COMPARE *const compare =
        Compare_OpenState(expected.state, &g_TestGame, &arena);
    Compare_StateRow(compare, 0, (const uint32_t[]) { 1, 2, 3, 4 });
    Compare_StateRow(compare, 1, (const uint32_t[]) { 5, 2, 9, 4 });
    Compare_StateRow(compare, 2, (const uint32_t[]) { 5, 2, 9, 4 });
    STATE_DIFF diff;
    Compare_CloseState(compare, &diff);
    M_Close(&expected);
    CHECK_EQ_INT(diff.rows, 3);
    CHECK(diff.differs);
    CHECK_EQ_INT(diff.first_row, 1);
    CHECK(diff.expected.values != nullptr && diff.actual.values != nullptr);
    if (diff.expected.values != nullptr && diff.actual.values != nullptr) {
        CHECK_EQ_INT(diff.expected.values[0], 1);
        CHECK_EQ_INT(diff.expected.values[3], 3);
        CHECK_EQ_INT(diff.actual.values[3], 9);
    }
    Arena_Free(&arena);
}

TEST(a_list_hash_differs_in_the_running_hash_and_at_the_check)
{
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    M_EXPECTED expected;
    M_Expect(&arena, &expected);
    STATE_COMPARE *const compare =
        Compare_OpenState(expected.state, &g_TestGame, &arena);
    Compare_StateRow(compare, 0, (const uint32_t[]) { 1, 2, 3, 7 });
    Compare_StateRow(compare, 1, (const uint32_t[]) { 5, 2, 3, 7 });
    STATE_DIFF diff;
    Compare_CloseState(compare, &diff);
    M_Close(&expected);
    // The low 4 bits of a hash miss one change in 16, but not in both rows
    // here, and the check finds the change in full.
    CHECK(diff.differs);
    CHECK(diff.check_expected != nullptr && diff.check_actual != nullptr);
    CHECK_EQ_INT(diff.check_row, 1);
    if (diff.check_expected != nullptr && diff.check_actual != nullptr) {
        CHECK_EQ_INT(diff.check_expected[4], 4);
        CHECK_EQ_INT(diff.check_actual[4], 7);
    }
    Arena_Free(&arena);
}

TEST(missing_rows_differ)
{
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    M_EXPECTED expected;
    M_Expect(&arena, &expected);
    STATE_COMPARE *const compare =
        Compare_OpenState(expected.state, &g_TestGame, &arena);
    Compare_StateRow(compare, 0, (const uint32_t[]) { 1, 2, 3, 4 });
    STATE_DIFF diff;
    Compare_CloseState(compare, &diff);
    M_Close(&expected);
    CHECK(diff.differs);
    CHECK_EQ_INT(diff.first_row, 1);
    CHECK(diff.actual.values == nullptr);
    CHECK(diff.expected.values != nullptr && diff.expected.values[0] == 1);
    Arena_Free(&arena);
}

static IMAGE M_Image(const uint8_t value)
{
    IMAGE image = Image_Create(2, 1, &g_HeapAllocator);
    memset(image.pixels, value, 8);
    return image;
}

TEST(images_give_xor_and_scaled_difference)
{
    IMAGE a = M_Image(0x10);
    IMAGE b = M_Image(0x10);
    b.pixels[1] = 0x13;
    b.pixels[2] = 0xf0;
    IMAGE xor_image;
    IMAGE delta;
    SHOT_DIFF diff;
    CHECK(Result_Ignore(Compare_Images(&a, &b, 5, &xor_image, &delta, &diff)));
    CHECK_EQ_INT(diff.frame, 5);
    CHECK_EQ_INT(diff.different_pixels, 1);
    CHECK_EQ_INT(diff.max_delta, 0xe0);
    CHECK_EQ_INT(xor_image.pixels[0], 0);
    CHECK_EQ_INT(xor_image.pixels[1], 0x03);
    CHECK_EQ_INT(xor_image.pixels[3], 255);
    CHECK_EQ_INT(delta.pixels[1], 24);
    CHECK_EQ_INT(delta.pixels[2], 255);
    CHECK_EQ_INT(delta.pixels[4], 0);
    Image_Free(&xor_image);
    Image_Free(&delta);
    Image_Free(&a);
    Image_Free(&b);
}

TEST(a_scan_counts_channels_past_the_tolerance_and_bounds_them)
{
    IMAGE a = Image_Create(3, 2, &g_HeapAllocator);
    IMAGE b = Image_Create(3, 2, &g_HeapAllocator);
    memset(a.pixels, 0x40, 24);
    memset(b.pixels, 0x40, 24);
    // Pixel (0, 0) differs by the tolerance, which counts as equal;
    // (1, 0) by one more and (2, 1) by 0x30.
    b.pixels[0] = 0x42;
    b.pixels[5] = 0x43;
    b.pixels[22] = 0x10;
    SHOT_DIFF diff;
    SHOT_BOX box;
    Compare_Scan(&a, &b, 7, 2, &diff, &box);
    CHECK_EQ_INT(diff.frame, 7);
    CHECK_EQ_INT(diff.different_pixels, 2);
    CHECK_EQ_INT(diff.max_delta, 0x30);
    CHECK_EQ_INT(box.left, 1);
    CHECK_EQ_INT(box.top, 0);
    CHECK_EQ_INT(box.right, 3);
    CHECK_EQ_INT(box.bottom, 2);
    Compare_Scan(&a, &a, 8, 0, &diff, &box);
    CHECK_EQ_INT(diff.different_pixels, 0);
    CHECK_EQ_INT(box.right, 0);
    Image_Free(&a);
    Image_Free(&b);
}

// Compares a and b pixel by pixel, channel by channel, as the reference
// that Compare_Scan must match.
static void M_ScanScalar(
    const IMAGE *const a, const IMAGE *const b, const uint8_t tolerance,
    SHOT_DIFF *const out, SHOT_BOX *const box)
{
    SHOT_DIFF diff = {};
    SHOT_BOX bounds = { .left = a->width, .top = a->height };
    for (int32_t y = 0; y < a->height; y++) {
        for (int32_t x = 0; x < a->width; x++) {
            const size_t pixel = ((size_t)y * (size_t)a->width + (size_t)x) * 4;
            uint8_t largest = 0;
            uint32_t sum = 0;
            for (size_t c = 0; c < 4; c++) {
                const uint8_t ca = a->pixels[pixel + c];
                const uint8_t cb = b->pixels[pixel + c];
                const uint8_t delta = ca > cb ? ca - cb : cb - ca;
                largest = delta > largest ? delta : largest;
                sum += delta;
            }
            if (largest <= tolerance) {
                continue;
            }
            diff.different_pixels++;
            diff.total_delta += (int64_t)sum;
            diff.max_delta =
                largest > diff.max_delta ? largest : diff.max_delta;
            bounds.left = x < bounds.left ? x : bounds.left;
            bounds.top = y < bounds.top ? y : bounds.top;
            bounds.right = x + 1 > bounds.right ? x + 1 : bounds.right;
            bounds.bottom = y + 1 > bounds.bottom ? y + 1 : bounds.bottom;
        }
    }
    *out = diff;
    *box = diff.different_pixels != 0 ? bounds : (SHOT_BOX) {};
}

// Returns the next value of a xorshift generator at *state.
static uint32_t M_Random(uint32_t *const state)
{
    uint32_t value = *state;
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    *state = value;
    return value;
}

// Fills b as a copy of a in which each channel, with odds of one in
// spread, moves by up to reach, wrapping around.
static void M_Perturb(
    const IMAGE *const a, IMAGE *const b, uint32_t *const state,
    const uint32_t spread, const uint32_t reach)
{
    const size_t size = (size_t)a->width * (size_t)a->height * 4;
    memcpy(b->pixels, a->pixels, size);
    for (size_t i = 0; i < size; i++) {
        if (M_Random(state) % spread != 0) {
            continue;
        }
        const uint32_t step = M_Random(state) % (2 * reach + 1);
        b->pixels[i] = (uint8_t)(b->pixels[i] + step - reach);
    }
}

static void M_CheckScanMatches(
    const IMAGE *const a, const IMAGE *const b, const uint8_t tolerance)
{
    SHOT_DIFF expected = {};
    SHOT_BOX expected_box = {};
    M_ScanScalar(a, b, tolerance, &expected, &expected_box);
    SHOT_DIFF actual = {};
    SHOT_BOX actual_box = {};
    Compare_Scan(a, b, 0, tolerance, &actual, &actual_box);
    CHECK_EQ_INT(actual.different_pixels, expected.different_pixels);
    CHECK_EQ_INT(actual.total_delta, expected.total_delta);
    CHECK_EQ_INT(actual.max_delta, expected.max_delta);
    CHECK_EQ_INT(actual_box.left, expected_box.left);
    CHECK_EQ_INT(actual_box.top, expected_box.top);
    CHECK_EQ_INT(actual_box.right, expected_box.right);
    CHECK_EQ_INT(actual_box.bottom, expected_box.bottom);
}

TEST(a_scan_matches_the_scalar_scan_on_random_rows)
{
    static const int32_t widths[] = { 1, 3, 4, 5, 7, 8, 13, 16, 17, 640 };
    static const uint8_t tolerances[] = { 0, 1, 2, 127, 254, 255 };
    static const uint32_t reaches[] = { 1, 2, 3, 128 };
    uint32_t state = 0x2545f491;
    for (size_t w = 0; w < sizeof(widths) / sizeof(widths[0]); w++) {
        const int32_t width = widths[w];
        const int32_t height = width == 640 ? 4 : 9;
        IMAGE a = Image_Create(width, height, &g_HeapAllocator);
        IMAGE b = Image_Create(width, height, &g_HeapAllocator);
        const size_t size = (size_t)width * (size_t)height * 4;
        for (size_t i = 0; i < size; i++) {
            a.pixels[i] = (uint8_t)M_Random(&state);
        }
        for (size_t r = 0; r < sizeof(reaches) / sizeof(reaches[0]); r++) {
            for (uint32_t spread = 1; spread <= 64; spread *= 8) {
                M_Perturb(&a, &b, &state, spread, reaches[r]);
                for (size_t t = 0; t < sizeof(tolerances); t++) {
                    M_CheckScanMatches(&a, &b, tolerances[t]);
                }
            }
        }
        Image_Free(&a);
        Image_Free(&b);
    }
}

TEST(a_scan_matches_the_scalar_scan_on_edge_rows)
{
    static const uint8_t tolerances[] = { 0, 1, 254, 255 };
    const int32_t width = 9;
    const int32_t height = 3;
    const size_t size = (size_t)width * (size_t)height * 4;
    IMAGE a = Image_Create(width, height, &g_HeapAllocator);
    IMAGE b = Image_Create(width, height, &g_HeapAllocator);
    // Moves one channel at a time, in every chunk position and the tail,
    // from 0 to 255, from 255 to 0 and by exactly the tolerance.
    for (size_t i = 0; i < size; i++) {
        for (size_t t = 0; t < sizeof(tolerances); t++) {
            const uint8_t tolerance = tolerances[t];
            memset(a.pixels, 0, size);
            memset(b.pixels, 0, size);
            b.pixels[i] = 255;
            M_CheckScanMatches(&a, &b, tolerance);
            M_CheckScanMatches(&b, &a, tolerance);
            b.pixels[i] = tolerance;
            M_CheckScanMatches(&a, &b, tolerance);
            M_CheckScanMatches(&b, &a, tolerance);
            memset(a.pixels, 0x80, size);
            memset(b.pixels, 0x80, size);
            b.pixels[i] =
                (uint8_t)(0x80 + (tolerance > 0x7f ? 0x7f : tolerance));
            M_CheckScanMatches(&a, &b, tolerance);
            b.pixels[i] = (uint8_t)(b.pixels[i] + 1);
            M_CheckScanMatches(&a, &b, tolerance);
            M_CheckScanMatches(&b, &a, tolerance);
        }
    }
    memset(a.pixels, 0, size);
    memset(b.pixels, 255, size);
    for (size_t t = 0; t < sizeof(tolerances); t++) {
        M_CheckScanMatches(&a, &b, tolerances[t]);
    }
    Image_Free(&a);
    Image_Free(&b);
}

static void M_Save(
    const char *const dir, const char *const name, const uint8_t value)
{
    char *const shots = TestDir_Join(dir, "shots");
    CHECK(Result_Ignore(File_MakeDir(shots)));
    char *const path = TestDir_Join(shots, name);
    WRITER writer;
    CHECK(Result_Ignore(Writer_OpenFile(&writer, path)));
    IMAGE image = M_Image(value);
    Image_EncodePng(&image, &writer);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    Image_Free(&image);
    Mem_Free(path);
    Mem_Free(shots);
}

TEST(shot_directories_compare_pair_by_pair)
{
    char *const root = TestDir_Prepare("shots");
    char *const a = TestDir_Join(root, "a");
    char *const b = TestDir_Join(root, "b");
    M_Save(a, "000100.png", 1);
    M_Save(b, "000100.png", 1);
    M_Save(a, "000200.png", 1);
    M_Save(b, "000200.png", 2);
    M_Save(a, "000300.png", 1);
    uint32_t different;
    CHECK(Result_Ignore(Compare_Shots(a, b, a, &different)));
    CHECK_EQ_INT(different, 2);
    char *const tsv = TestDir_Join(a, "shots.tsv");
    READER reader;
    CHECK(Result_Ignore(Reader_OpenFile(&reader, tsv)));
    const size_t size = Reader_Remaining(&reader);
    char *const text = Mem_AllocZ(size + 1);
    Reader_ReadBytes(&reader, text, size);
    Reader_Close(&reader);
    CHECK_EQ_STR(
        text,
        "frame\tdifferent_pixels\tmax_delta\n100\t0\t0\n200\t2\t1\n300\t-"
        "1\t0\n");
    char *const xor_path = TestDir_Join(a, "xor/000200.png");
    char *const same_path = TestDir_Join(a, "xor/000100.png");
    char *const delta_path = TestDir_Join(a, "delta/000200.png");
    CHECK(File_Exists(xor_path));
    CHECK(File_Exists(delta_path));
    CHECK(!File_Exists(same_path));
    Mem_Free(xor_path);
    Mem_Free(same_path);
    Mem_Free(delta_path);
    Mem_Free(text);
    Mem_Free(tsv);
    Mem_Free(a);
    Mem_Free(b);
    Mem_Free(root);
}
