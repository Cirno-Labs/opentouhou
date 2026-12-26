#include "tests/test.h"
#include "tests/test_allocator.h"

#include "core/base/memory.h"
#include "core/toml.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

// Parses text with a test allocator, so that each test also checks that
// Toml_Free releases everything. Returns nullptr on failure, after printing
// the message.
static TOML *M_Parse(TEST_ALLOCATOR *const test, const char *const text)
{
    TestAllocator_Init(test);
    TOML *toml = nullptr;
    const RESULT result =
        Toml_Parse(text, strlen(text), &test->allocator, &toml);
    if (!IS_OK(result)) {
        printf("    %s\n", result.message);
    }
    return Result_Ignore(result) ? toml : nullptr;
}

static void M_Free(TEST_ALLOCATOR *const test, TOML *const toml)
{
    Toml_Free(toml);
    CHECK_EQ_INT(test->live_blocks, 0);
}

// Returns the whole key of value i of toml, joined by '.', in a buffer that
// is valid until the next call.
static const char *M_Key(const TOML *const toml, const int32_t i)
{
    static char key[256];
    char *const joined = TomlValue_Key(&toml->values[i], 0);
    snprintf(key, sizeof(key), "%s", joined);
    Mem_Free(joined);
    return key;
}

// Returns the failure message of parsing text, or "(success)". The string
// is valid until the next call.
static const char *M_Error(const char *const text)
{
    static char message[256];
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    TOML *toml = nullptr;
    const RESULT result =
        Toml_Parse(text, strlen(text), &test.allocator, &toml);
    if (IS_OK(result)) {
        Toml_Free(toml);
        return "(success)";
    }
    snprintf(message, sizeof(message), "%s", result.message);
    Result_Ignore(result);
    if (toml != nullptr || test.live_blocks != 0) {
        return "(failure with output or memory left)";
    }
    return message;
}

// Parses text, which must give one string, and returns it in a buffer that
// is valid until the next call.
static const char *M_String(const char *const text)
{
    static char string[256];
    TEST_ALLOCATOR test;
    TOML *const toml = M_Parse(&test, text);
    if (toml == nullptr) {
        return "(failure)";
    }
    const bool one = toml->count == 1 && toml->values[0].type == TOML_STRING;
    snprintf(string, sizeof(string), "%s", one ? toml->values[0].string : "?");
    M_Free(&test, toml);
    return string;
}

TEST(tables_and_dotted_keys_give_whole_keys)
{
    TEST_ALLOCATOR test;
    TOML *const toml = M_Parse(
        &test,
        "top = 1\n"
        "\n"
        "[a.b]   # a comment\n"
        "c.d = 2\n"
        " e = 3\n"
        "[ x . \"y z\" . 'w' ]\n"
        "v = 4\n");
    CHECK(toml != nullptr);
    CHECK_EQ_INT(toml->count, 4);
    CHECK_EQ_STR(M_Key(toml, 0), "top");
    CHECK_EQ_STR(M_Key(toml, 1), "a.b.c.d");
    CHECK_EQ_STR(M_Key(toml, 2), "a.b.e");
    CHECK_EQ_STR(M_Key(toml, 3), "x.y z.w.v");
    CHECK_EQ_INT(toml->values[1].depth, 4);
    CHECK_EQ_INT(toml->values[1].line, 4);
    CHECK_EQ_INT(toml->values[3].line, 7);
    CHECK_EQ_INT(toml->values[3].integer, 4);
    char *const tail = TomlValue_Key(&toml->values[1], 2);
    CHECK_EQ_STR(tail, "c.d");
    Mem_Free(tail);
    M_Free(&test, toml);
}

TEST(keys_may_be_quoted_digits_or_empty)
{
    TEST_ALLOCATOR test;
    TOML *const toml = M_Parse(
        &test,
        "\"0.60.0.0\" = 'a'\n"
        "1.2 = 'b'\n"
        "\"\" = 'c'\n"
        "'quoted \"x\"' = 'd'\n"
        "\"\\u00e9\" = 'e'\n"
        "bare-key_9 = 'f'\n");
    CHECK(toml != nullptr);
    CHECK_EQ_INT(toml->count, 6);
    CHECK_EQ_INT(toml->values[0].depth, 1);
    CHECK_EQ_STR(toml->values[0].parts[0], "0.60.0.0");
    CHECK_EQ_INT(toml->values[1].depth, 2);
    CHECK_EQ_STR(M_Key(toml, 1), "1.2");
    CHECK_EQ_STR(toml->values[2].parts[0], "");
    CHECK_EQ_STR(toml->values[3].parts[0], "quoted \"x\"");
    CHECK_EQ_STR(toml->values[4].parts[0], "\xC3\xA9");
    CHECK_EQ_STR(toml->values[5].parts[0], "bare-key_9");
    M_Free(&test, toml);
}

TEST(basic_strings_take_toml_escapes)
{
    CHECK_EQ_STR(M_String("s = \"a\\tb\\nc\\\\d\\\"e\""), "a\tb\nc\\d\"e");
    CHECK_EQ_STR(M_String("s = \"\\b\\f\\r\""), "\b\f\r");
    CHECK_EQ_STR(
        M_String("s = \"\\u3042\\U0001F600\""), "\xE3\x81\x82\xF0\x9F\x98\x80");
    CHECK_EQ_STR(
        M_String("s = \"# not a comment\" # a comment"), "# not a comment");
    CHECK_EQ_STR(M_String("s = \"\""), "");
    CHECK_EQ_STR(M_String("s = \"tab\tinside\""), "tab\tinside");
}

TEST(literal_strings_take_no_escapes)
{
    CHECK_EQ_STR(M_String("s = 'C:\\path\\n'"), "C:\\path\\n");
    CHECK_EQ_STR(M_String("s = '<c$\"Reimu\"$>'"), "<c$\"Reimu\"$>");
    CHECK_EQ_STR(M_String("s = ''"), "");
}

TEST(multiline_strings_follow_toml)
{
    // The line break right after the opening quotes is dropped.
    CHECK_EQ_STR(M_String("s = \"\"\"\nab\ncd\"\"\""), "ab\ncd");
    CHECK_EQ_STR(M_String("s = \"\"\"\r\nab\r\ncd\"\"\""), "ab\ncd");
    // A backslash at the end of a line drops the break and the blanks.
    CHECK_EQ_STR(M_String("s = \"\"\"a \\\n   \n  b\"\"\""), "a b");
    CHECK_EQ_STR(M_String("s = \"\"\"a \\  \n b\"\"\""), "a b");
    // Up to two quotes may stand before the closing ones.
    CHECK_EQ_STR(M_String("s = \"\"\"x\"\"\"\"\""), "x\"\"");
    CHECK_EQ_STR(M_String("s = \"\"\"\"x\"\"\"\""), "\"x\"");
    CHECK_EQ_STR(M_String("s = \"\"\"a\"b\"\"c\"\"\""), "a\"b\"\"c");
    CHECK_EQ_STR(M_String("s = '''\nC:\\x\n'y' '''"), "C:\\x\n'y' ");
    CHECK_EQ_STR(M_String("s = ''''x'''''"), "'x''");
    CHECK_EQ_STR(M_String("s = \"\"\"\"\"\""), "");
}

TEST(multiline_strings_count_their_lines)
{
    TEST_ALLOCATOR test;
    TOML *const toml = M_Parse(&test, "a = \"\"\"\n1\n2\n\"\"\"\nb = 1\n");
    CHECK(toml != nullptr);
    CHECK_EQ_INT(toml->values[0].line, 1);
    CHECK_EQ_INT(toml->values[1].line, 5);
    M_Free(&test, toml);
}

TEST(integers_and_booleans)
{
    TEST_ALLOCATOR test;
    TOML *const toml = M_Parse(
        &test,
        "a = 0\n"
        "b = -17\n"
        "c = +99\n"
        "d = 1_000_000\n"
        "e = 0xDEAD_beef\n"
        "f = 0o755\n"
        "g = 0b1101\n"
        "h = 9223372036854775807\n"
        "i = -9223372036854775808\n"
        "j = true\n"
        "k = false # a comment\n");
    CHECK(toml != nullptr);
    CHECK_EQ_INT(toml->count, 11);
    const int64_t expected[] = {
        0, -17, 99, 1000000, 0xDEADBEEF, 0755, 13, INT64_MAX, INT64_MIN,
    };
    for (int32_t i = 0; i < 9; i++) {
        CHECK_EQ_INT(toml->values[i].type, TOML_INTEGER);
        CHECK(toml->values[i].integer == expected[i]);
    }
    CHECK_EQ_INT(toml->values[9].type, TOML_BOOLEAN);
    CHECK(toml->values[9].boolean);
    CHECK(!toml->values[10].boolean);
    M_Free(&test, toml);
}

TEST(floats)
{
    TEST_ALLOCATOR test;
    TOML *const toml = M_Parse(
        &test,
        "a = 1.5\n"
        "b = -0.5\n"
        "c = 1e3\n"
        "d = 6.25E-2\n"
        "e = 1_000.000_5\n"
        "f = -inf\n"
        "g = nan\n");
    CHECK(toml != nullptr);
    CHECK_EQ_INT(toml->count, 7);
    const double expected[] = {
        1.5, -0.5, 1000.0, 0.0625, 1000.0005, -HUGE_VAL,
    };
    for (int32_t i = 0; i < 6; i++) {
        CHECK_EQ_INT(toml->values[i].type, TOML_FLOAT);
        CHECK(toml->values[i].floating == expected[i]);
    }
    CHECK(isnan(toml->values[6].floating));
    M_Free(&test, toml);
}

TEST(malformed_floats_are_failures)
{
    CHECK_EQ_STR(M_Error("f = .5\n"), "line 1: a value that TOML lacks");
    CHECK_EQ_STR(M_Error("f = 5.\n"), "line 1: a value that TOML lacks");
    CHECK_EQ_STR(M_Error("f = 1e\n"), "line 1: a value that TOML lacks");
    CHECK_EQ_STR(M_Error("f = 1.2.3\n"), "line 1: a value that TOML lacks");
    CHECK_EQ_STR(M_Error("f = 01.5\n"), "line 1: a number with a leading zero");
    CHECK_EQ_STR(
        M_Error("f = 1_.5\n"), "line 1: a '_' that is not between digits");
}

TEST(a_byte_order_mark_and_crlf_are_read)
{
    TEST_ALLOCATOR test;
    TOML *const toml = M_Parse(&test, "\xEF\xBB\xBFk = 'v'\r\n[t]\r\nx = 1");
    CHECK(toml != nullptr);
    CHECK_EQ_INT(toml->count, 2);
    CHECK_EQ_STR(M_Key(toml, 1), "t.x");
    M_Free(&test, toml);
}

TEST(an_empty_text_has_no_values)
{
    TEST_ALLOCATOR test;
    TOML *const toml = M_Parse(&test, "# only a comment\n\n   \n");
    CHECK(toml != nullptr);
    CHECK_EQ_INT(toml->count, 0);
    M_Free(&test, toml);
}

TEST(array_elements_are_items_in_order)
{
    TEST_ALLOCATOR test;
    TOML *const toml = M_Parse(
        &test,
        "[t]\n"
        "a = [\n"
        "  \"x\", # a comment\n"
        "  { gaiji = 9, b.c = true },\n"
        "  7,\n"
        "]\n"
        "e = []\n");
    CHECK(toml != nullptr);
    CHECK_EQ_INT(toml->count, 5);
    CHECK_EQ_STR(M_Key(toml, 0), "t.a");
    CHECK_EQ_INT(toml->values[0].item, 0);
    CHECK_EQ_INT(toml->values[0].item_depth, 2);
    CHECK_EQ_INT(toml->values[0].line, 3);
    CHECK_EQ_STR(M_Key(toml, 1), "t.a.gaiji");
    CHECK_EQ_INT(toml->values[1].item, 1);
    CHECK_EQ_INT(toml->values[1].integer, 9);
    CHECK_EQ_STR(M_Key(toml, 2), "t.a.b.c");
    CHECK_EQ_INT(toml->values[2].item, 1);
    CHECK_EQ_INT(toml->values[2].line, 4);
    CHECK_EQ_INT(toml->values[3].item, 2);
    CHECK_EQ_INT(toml->values[3].integer, 7);
    CHECK_EQ_STR(M_Key(toml, 4), "t.e");
    CHECK_EQ_INT(toml->values[4].type, TOML_EMPTY_ARRAY);
    CHECK_EQ_INT(toml->values[4].item, -1);
    M_Free(&test, toml);
}

TEST(an_inline_table_gives_dotted_values)
{
    TEST_ALLOCATOR test;
    TOML *const toml = M_Parse(&test, "t = { a = 1, b = { c = \"x\" } }\n");
    CHECK(toml != nullptr);
    CHECK_EQ_INT(toml->count, 2);
    CHECK_EQ_STR(M_Key(toml, 0), "t.a");
    CHECK_EQ_INT(toml->values[0].item, -1);
    CHECK_EQ_STR(M_Key(toml, 1), "t.b.c");
    M_Free(&test, toml);
}

TEST(an_inline_table_is_closed)
{
    CHECK_EQ_STR(
        M_Error("t = { a = 1 }\nt.b = 2\n"),
        "line 2: the table t is defined elsewhere");
    CHECK_EQ_STR(
        M_Error("t = { a = 1 }\n[t]\n"), "line 2: t is a value, not a table");
    CHECK_EQ_STR(
        M_Error("t = { a = 1, a = 2 }\n"), "line 1: the key a is given twice");
    CHECK_EQ_STR(
        M_Error("a = [{ b = 1, b = 2 }]\n"),
        "line 1: the key b is given twice");
    CHECK_EQ_STR(M_Error("a = [{ b = 1 }, { b = 2 }]\n"), "(success)");
    CHECK_EQ_STR(M_Error("t = { a = 1,\n b = 2 }\n"), "line 1: a key expected");
    CHECK_EQ_STR(
        M_Error("a = [1 2]\n"), "line 1: ',' or ']' expected in an array");
}

TEST(what_this_reader_does_not_take_names_its_line)
{
    CHECK_EQ_STR(
        M_Error("a = 1\nb = [1, [2]]\n"),
        "line 2: an array in an array, which this reader does not take");
    CHECK_EQ_STR(
        M_Error("[[t]]\n"),
        "line 1: an array of tables, which this reader does not take");
    CHECK_EQ_STR(
        M_Error("d = 1979-05-27\n"),
        "line 1: a date, which this reader does not take");
    CHECK_EQ_STR(
        M_Error("d = 07:32:00\n"),
        "line 1: a date, which this reader does not take");
}

TEST(keys_and_tables_given_twice_fail)
{
    CHECK_EQ_STR(M_Error("a = 1\na = 2\n"), "line 2: the key a is given twice");
    CHECK_EQ_STR(
        M_Error("a = 1\n\"a\" = 2\n"), "line 2: the key a is given twice");
    CHECK_EQ_STR(M_Error("[t]\n[t]\n"), "line 2: the table t is defined twice");
    CHECK_EQ_STR(
        M_Error("a = 1\na.b = 2\n"), "line 2: a is a value, not a table");
    CHECK_EQ_STR(
        M_Error("a.b = 1\na = 2\n"), "line 2: the key a is given twice");
    CHECK_EQ_STR(
        M_Error("a.b = 1\n[a]\n"), "line 2: the table a is defined twice");
    CHECK_EQ_STR(
        M_Error("[a]\nb.c = 1\n[a.b]\n"),
        "line 3: the table b is defined twice");
    CHECK_EQ_STR(
        M_Error("[a.b.c]\n[a]\nb.d = 1\n"),
        "line 3: the table b is defined elsewhere");
    CHECK_EQ_STR(M_Error("a = 1\n[a]\n"), "line 2: a is a value, not a table");
}

TEST(tables_that_toml_allows_to_reopen)
{
    // A table named on the way to another may be defined later, and a
    // table that dotted keys defined may hold sub-tables.
    CHECK_EQ_STR(M_Error("[a.b]\nx = 1\n[a]\ny = 2\n"), "(success)");
    CHECK_EQ_STR(M_Error("[a]\nb.c = 1\n[a.b.d]\ne = 2\n"), "(success)");
    CHECK_EQ_STR(M_Error("a.b = 1\na.c = 2\n"), "(success)");
}

TEST(bad_strings_fail)
{
    CHECK_EQ_STR(
        M_Error("s = \"abc\nd\"\n"),
        "line 1: a string that does not end on its line");
    CHECK_EQ_STR(M_Error("s = \"abc"), "line 1: a string that does not end");
    CHECK_EQ_STR(
        M_Error("s = \"\"\"abc\n"), "line 2: a string that does not end");
    CHECK_EQ_STR(M_Error("s = \"\\q\"\n"), "line 1: an escape that TOML lacks");
    CHECK_EQ_STR(
        M_Error("s = \"\\x41\"\n"), "line 1: an escape that TOML lacks");
    CHECK_EQ_STR(
        M_Error("s = \"a \\ b\"\n"), "line 1: an escape that TOML lacks");
    CHECK_EQ_STR(M_Error("s = \"\\u12\"\n"), "line 1: \\u needs 4 hex digits");
    CHECK_EQ_STR(
        M_Error("s = \"\\uD800\"\n"),
        "line 1: an escape that names no Unicode character");
    CHECK_EQ_STR(
        M_Error("s = \"\\U00110000\"\n"),
        "line 1: an escape that names no Unicode character");
    CHECK_EQ_STR(
        M_Error("s = \"\\u0000\"\n"),
        "line 1: an escape of U+0000, which no string takes");
    CHECK_EQ_STR(
        M_Error("s = \"a\x01\"\n"), "line 1: a control character in a string");
    CHECK_EQ_STR(
        M_Error("s = \"\"\"x\"\"\"\"\"\"\n"),
        "line 1: too many quotes at the end of a string");
    CHECK_EQ_STR(
        M_Error("s = '''a\rb'''\n"),
        "line 1: a carriage return without a line feed");
    CHECK_EQ_STR(
        M_Error("s = \"\xC3\"\n"), "line 1: invalid UTF-8 or a NUL byte");
    CHECK_EQ_STR(
        M_Error("# \x7F\n"), "line 1: a control character in a comment");
}

TEST(bad_keys_and_lines_fail)
{
    CHECK_EQ_STR(M_Error("= 1\n"), "line 1: a key expected");
    CHECK_EQ_STR(M_Error("a. = 1\n"), "line 1: a key expected");
    CHECK_EQ_STR(M_Error("a b = 1\n"), "line 1: '=' expected after a key");
    CHECK_EQ_STR(M_Error("a\n"), "line 1: '=' expected after a key");
    CHECK_EQ_STR(M_Error("a =\n"), "line 1: a value expected");
    CHECK_EQ_STR(M_Error("a = 1 2\n"), "line 1: the end of the line expected");
    CHECK_EQ_STR(M_Error("[a\n"), "line 1: ']' expected after a table's name");
    CHECK_EQ_STR(M_Error("[]\n"), "line 1: a key expected");
    CHECK_EQ_STR(
        M_Error("\"\"\"k\"\"\" = 1\n"), "line 1: '=' expected after a key");
    CHECK_EQ_STR(M_Error("a = yes\n"), "line 1: a value that TOML lacks");
    CHECK_EQ_STR(M_Error("a = truex\n"), "line 1: a value that TOML lacks");
}

TEST(bad_integers_fail)
{
    CHECK_EQ_STR(M_Error("a = 012\n"), "line 1: a number with a leading zero");
    CHECK_EQ_STR(
        M_Error("a = 1__2\n"), "line 1: a '_' that is not between digits");
    CHECK_EQ_STR(M_Error("a = _1\n"), "line 1: a value that TOML lacks");
    CHECK_EQ_STR(
        M_Error("a = 1_\n"), "line 1: a '_' that is not between digits");
    CHECK_EQ_STR(
        M_Error("a = -0x1\n"),
        "line 1: a sign before a hex, octal or binary number");
    CHECK_EQ_STR(M_Error("a = 0b102\n"), "line 1: a value that TOML lacks");
    CHECK_EQ_STR(
        M_Error("a = 9223372036854775808\n"),
        "line 1: an integer that needs more than 64 bits");
    CHECK_EQ_STR(
        M_Error("a = -9223372036854775809\n"),
        "line 1: an integer that needs more than 64 bits");
}
