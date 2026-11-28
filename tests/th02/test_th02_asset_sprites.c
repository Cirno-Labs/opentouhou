#include "tests/test.h"
#include "th02/assets/sprites.c"

#include "core/base/memory.h"

#include <string.h>

TEST(bfnt_appends_at_cursor_and_keeps_prefix_on_capacity_failure)
{
    PATTERN_BANK bank;
    PatternBank_Init(&bank, &g_HeapAllocator);
    const uint8_t pixels[24] = { 1, 2, 3, 4, 5, 6, 7, 8, 15 };
    BFNT sprites = { .width = 8,
                     .height = 1,
                     .count = 3,
                     .first = 40,
                     .bits_per_pixel = 4,
                     .pixels = pixels };
    CHECK(Result_Ignore(PatternBank_SetNext(&bank, 510)));
    CHECK(!Result_Ignore(M_AppendPatterns(&bank, &sprites)));
    CHECK_EQ_INT(bank.next, 512);
    CHECK_EQ_INT(bank.entries[510].size, 0x0101);
    CHECK_EQ_INT(bank.entries[510].data[0], 255);
    CHECK_EQ_INT(bank.entries[511].data[0], 128);
    CHECK(bank.entries[40].data == nullptr);
    sprites.bits_per_pixel = 1;
    CHECK(!Result_Ignore(M_AppendPatterns(&bank, &sprites)));
    CHECK_EQ_INT(bank.next, 512);
    PatternBank_Reset(&bank);
}
