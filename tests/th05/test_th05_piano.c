#include "tests/test.h"
#include "th05/display/video.h"
#include "th05/piano.h"

#include <string.h>

#define M_TOP(row) ((size_t)64 + (row) * 18)

static uint8_t M_Pixel(const size_t x, const size_t y)
{
    return g_Video->pages[0][y * VIDEO_WIDTH + x];
}

static void M_Set(const size_t x, const size_t y, const uint8_t color)
{
    Video_WritePixel((uint32_t)(y * VIDEO_WIDTH + x), 0, color);
}

static void M_Rests(uint8_t notes[PIANO_PARTS])
{
    memset(notes, 0xff, PIANO_PARTS);
}

// Draws the empty keyboards and settles both pages' notes on rests.
static void M_Begin(void)
{
    Video_Init(&g_HeapAllocator);
    Piano_Reset();
    Piano_DrawAll();
    uint8_t notes[PIANO_PARTS];
    M_Rests(notes);
    Piano_Update(notes);
    Piano_Update(notes);
}

static bool M_RowIsBlank(const uint8_t row)
{
    for (size_t y = M_TOP(row); y < M_TOP(row) + 15; y++) {
        for (size_t x = 384; x < 608; x++) {
            if (M_Pixel(x, y) == 5) {
                return false;
            }
        }
    }
    return true;
}

TEST(draw_all_puts_white_and_black_keys_and_part_labels)
{
    M_Begin();
    for (uint8_t row = 0; row < 6; row++) {
        CHECK_EQ_INT(M_Pixel(384, M_TOP(row) + 12), 3);
        CHECK_EQ_INT(M_Pixel(386, M_TOP(row) + 12), 3);
        CHECK_EQ_INT(M_Pixel(387, M_TOP(row) + 12), 0);
        CHECK_EQ_INT(M_Pixel(386, M_TOP(row)), 1);
        CHECK_EQ_INT(M_Pixel(386, M_TOP(row) + 8), 1);
        CHECK_EQ_INT(M_Pixel(386, M_TOP(row) + 9), 3);
        CHECK_EQ_INT(M_Pixel(607, M_TOP(row) + 14), 0);
        CHECK(M_RowIsBlank(row));
    }
    // F of FM1 and S of SSG, from their first glyph rows.
    CHECK_EQ_INT(M_Pixel(352, M_TOP(0) + 4), 0);
    CHECK_EQ_INT(M_Pixel(354, M_TOP(0) + 4), 5);
    CHECK_EQ_INT(M_Pixel(353, M_TOP(5) + 4), 5);
    CHECK_EQ_INT(M_Pixel(352, M_TOP(5) + 4), 0);
    Video_Shutdown();
}

TEST(each_fm_part_presses_and_releases_its_own_key)
{
    M_Begin();
    uint8_t notes[PIANO_PARTS];
    for (uint8_t part = 0; part < 5; part++) {
        M_Rests(notes);
        notes[part] = 0x40;
        Piano_Update(notes);
        const size_t top = M_TOP(part);
        CHECK_EQ_INT(M_Pixel(496, top), 5);
        CHECK_EQ_INT(M_Pixel(497, top + 8), 5);
        CHECK_EQ_INT(M_Pixel(498, top), 1);
        CHECK_EQ_INT(M_Pixel(498, top + 12), 5);
        CHECK_EQ_INT(M_Pixel(499, top + 12), 0);
        for (uint8_t other = 0; other < 6; other++) {
            CHECK(other == part || M_RowIsBlank(other));
        }
        M_Rests(notes);
        Piano_Update(notes);
        CHECK_EQ_INT(M_Pixel(496, top), 3);
        CHECK(M_RowIsBlank(part));
        Piano_Update(notes);
    }
    Video_Shutdown();
}

TEST(a_changed_part_redraws_on_the_next_call_too_then_stops)
{
    M_Begin();
    uint8_t notes[PIANO_PARTS];
    M_Rests(notes);
    notes[2] = 0x40;
    Piano_Update(notes);
    M_Set(496, M_TOP(2) + 12, 9);
    M_Set(496, M_TOP(1) + 12, 9);
    Piano_Update(notes);
    CHECK_EQ_INT(M_Pixel(496, M_TOP(2) + 12), 5);
    CHECK_EQ_INT(M_Pixel(496, M_TOP(1) + 12), 9);
    M_Set(496, M_TOP(2) + 12, 9);
    Piano_Update(notes);
    CHECK_EQ_INT(M_Pixel(496, M_TOP(2) + 12), 9);
    Video_Shutdown();
}

TEST(all_parts_press_at_once_and_ssg_shares_the_last_row)
{
    M_Begin();
    const uint8_t notes[PIANO_PARTS] = {
        0x00, 0x15, 0x27, 0x3b, 0x71, 0x00, 0x01,
    };
    Piano_Update(notes);
    CHECK_EQ_INT(M_Pixel(384, M_TOP(0)), 5);
    // F of octave 1: 384 + 28 + 12.
    CHECK_EQ_INT(M_Pixel(424, M_TOP(1)), 5);
    // G of octave 2: only its middle dot shows between the black keys.
    CHECK_EQ_INT(M_Pixel(456, M_TOP(2)), 1);
    CHECK_EQ_INT(M_Pixel(457, M_TOP(2)), 5);
    // B of octave 3: its right two dots, then all three below.
    CHECK_EQ_INT(M_Pixel(493, M_TOP(3)), 5);
    CHECK_EQ_INT(M_Pixel(492, M_TOP(3) + 12), 5);
    // C sharp of octave 7: 384 + 196 + 2, eight rows high.
    CHECK_EQ_INT(M_Pixel(582, M_TOP(4)), 5);
    CHECK_EQ_INT(M_Pixel(583, M_TOP(4) + 7), 5);
    CHECK_EQ_INT(M_Pixel(582, M_TOP(4) + 8), 1);
    CHECK_EQ_INT(M_Pixel(384, M_TOP(5)), 5);
    CHECK_EQ_INT(M_Pixel(386, M_TOP(5)), 5);
    CHECK_EQ_INT(M_Pixel(388, M_TOP(5)), 1);
    const uint8_t rests[PIANO_PARTS] = {
        0x00, 0x15, 0x27, 0x3b, 0x71, 0xff, 0xff,
    };
    Piano_Update(rests);
    CHECK(M_RowIsBlank(5));
    CHECK_EQ_INT(M_Pixel(384, M_TOP(0)), 5);
    Video_Shutdown();
}

TEST(notes_outside_the_keyboard_press_nothing)
{
    M_Begin();
    const uint8_t notes[PIANO_PARTS] = {
        0x0c, 0x0e, 0x80, 0xf0, 0x7c, 0x8b, 0x1d,
    };
    Piano_Update(notes);
    for (uint8_t row = 0; row < 6; row++) {
        CHECK(M_RowIsBlank(row));
    }
    for (size_t y = 0; y < VIDEO_HEIGHT; y++) {
        for (size_t x = 608; x < VIDEO_WIDTH; x++) {
            CHECK_EQ_INT(M_Pixel(x, y), 0);
        }
    }
    Video_Shutdown();
}
