#include "tests/test.h"
#include "tests/test_allocator.h"

#include "core/base/memory.h"
#include "core/base/string.h"

#include <string.h>

TEST(dup_copies_the_text)
{
    const char *const text = "東方";
    char *const copy = Str_Dup(text);
    CHECK(copy != text);
    CHECK_EQ_STR(copy, text);
    Mem_Free(copy);
}

TEST(dup_with_copies_the_text_from_the_allocator)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    const char *const text = "東方";
    char *const copy = Str_DupWith(&test.allocator, text);
    CHECK(copy != text);
    CHECK_EQ_STR(copy, text);
    CHECK_EQ_INT(test.live_blocks, 1);
    Allocator_Free(&test.allocator, copy, strlen(copy) + 1);
    CHECK_EQ_INT(test.live_blocks, 0);
    CHECK_EQ_INT(test.size_errors, 0);
}

TEST(format_returns_the_whole_text)
{
    char *const text = Str_Format("%s-%03d", "th", 6);
    CHECK_EQ_STR(text, "th-006");
    Mem_Free(text);

    char long_text[3001];
    memset(long_text, 'x', sizeof(long_text) - 1);
    long_text[sizeof(long_text) - 1] = '\0';
    char *const formatted = Str_Format("<%s>", long_text);
    CHECK_EQ_INT(strlen(formatted), 3002);
    CHECK(formatted[3001] == '>');
    Mem_Free(formatted);
}

TEST(starts_with)
{
    CHECK(Str_StartsWith("th06.exe", "th06"));
    CHECK(Str_StartsWith("th06", ""));
    CHECK(!Str_StartsWith("th0", "th06"));
    CHECK(!Str_StartsWith("th07", "th06"));
}

TEST(ends_with)
{
    CHECK(Str_EndsWith("stage1.std", ".std"));
    CHECK(Str_EndsWith("stage1.std", ""));
    CHECK(!Str_EndsWith("std", ".std"));
    CHECK(!Str_EndsWith("stage1.ecl", ".std"));
}

TEST(equal_ignore_case_folds_ascii_only)
{
    CHECK(Str_EqualIgnoreCase("TITLE.ANM", "title.anm"));
    CHECK(Str_EqualIgnoreCase("", ""));
    CHECK(!Str_EqualIgnoreCase("title", "titles"));
    CHECK(!Str_EqualIgnoreCase("titles", "title"));
    CHECK(!Str_EqualIgnoreCase("Ä", "ä"));
    CHECK(!Str_EqualIgnoreCase("[", "{"));
}

TEST(to_lower_folds_ascii_only)
{
    char text[] = "MS Gothic Ä[Z]";
    Str_ToLower(text);
    CHECK(strcmp(text, "ms gothic Ä[z]") == 0);
}

TEST(unescape_percents_prints_a_format_without_arguments)
{
    char text[] = "-10%% Reflowering- %%%d %";
    Str_UnescapePercents(text);
    CHECK(strcmp(text, "-10% Reflowering- %%d %") == 0);
}

TEST(format_no_args_prints_a_format_without_arguments)
{
    char *const text = Str_Format("-10%% Reflowering- %d %");
    CHECK(strcmp(text, "-10% Reflowering- %d %") == 0);
    Mem_Free(text);
    CHECK(Str_FormatNoArgs(nullptr) == nullptr);
}

TEST(parse_u32_reads_whole_decimal_numbers)
{
    uint32_t value = 7;
    CHECK(Str_ParseU32("0", &value) && value == 0);
    CHECK(Str_ParseU32("00042", &value) && value == 42);
    CHECK(Str_ParseU32("4294967295", &value) && value == UINT32_MAX);
    value = 7;
    CHECK(!Str_ParseU32("", &value));
    CHECK(!Str_ParseU32("4294967296", &value));
    CHECK(!Str_ParseU32("99999999999999999999", &value));
    CHECK(!Str_ParseU32("12x", &value));
    CHECK(!Str_ParseU32("-1", &value));
    CHECK(!Str_ParseU32("+1", &value));
    CHECK(!Str_ParseU32(" 1", &value));
    CHECK(!Str_ParseU32("1 ", &value));
    CHECK_EQ_INT(value, 7);
}
