#include "tests/test.h"
#include "tests/thcrap/msg09_fixture.h"
#include "thcrap/msg09.h"
#include "thcrap/script_diff.h"

#include "core/base/arena.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "core/json.h"

#include <string.h>

static const uint8_t m_Msg09Fixture[] = { MSG09_FIXTURE_BYTES };

// Returns script with diff applied, as a new string, or nullptr when
// diff does not parse.
static char *M_ApplyEnd(
    const char *const script, const size_t size, const char *const diff)
{
    ARENA arena;
    Arena_Create(&arena, "test", 1 << 16);
    JSON_VALUE *tree = nullptr;
    if (!Result_Log(
            Json_Parse(diff, strlen(diff), Arena_Allocator(&arena), &tree),
            LOG_LEVEL_ERROR)) {
        Arena_Free(&arena);
        return nullptr;
    }
    size_t patched_size;
    uint8_t *const patched = ThcrapScriptDiff_ApplyEnd(
        (const uint8_t *)script, size, tree, &patched_size);
    char *const text = Mem_AllocZ(patched_size + 1);
    memcpy(text, patched, patched_size);
    Mem_Free(patched);
    Arena_Free(&arena);
    return text;
}

static void M_CheckEnd(
    const char *const script, const size_t size, const char *const diff,
    const char *const expected, const size_t expected_size)
{
    char *const text = M_ApplyEnd(script, size, diff);
    CHECK(text != nullptr && memcmp(text, expected, expected_size) == 0);
    CHECK(text != nullptr && text[expected_size] == '\0');
    Mem_Free(text);
}

#define M_CHECK_END(script_, diff_, expected_)                                 \
    M_CheckEnd(                                                                \
        script_, sizeof(script_) - 1, diff_, expected_, sizeof(expected_) - 1)

#define M_END_SCRIPT                                                           \
    "@c255\0\r\n"                                                              \
    "A1\0\r\n"                                                                 \
    "A2\0\r\n"                                                                 \
    "@w10\0"                                                                   \
    "0\0\r\n"                                                                  \
    "B1\0\r\n"                                                                 \
    "@z\r\n"

TEST(a_jdiff_replaces_the_text_block_its_line_starts)
{
    M_CHECK_END(
        M_END_SCRIPT, "{'1': {lines: ['One', 'Two', 'Three']}}",
        "@c255\0\r\n"
        "One\r\nTwo\r\nThree\r\n"
        "@w10\0"
        "0\0\r\n"
        "B1\0\r\n"
        "@z\r\n");
}

TEST(a_jdiff_counts_the_command_lines)
{
    M_CHECK_END(
        M_END_SCRIPT, "{'4': {lines: ['Bee']}}",
        "@c255\0\r\n"
        "A1\0\r\n"
        "A2\0\r\n"
        "@w10\0"
        "0\0\r\n"
        "Bee\r\n"
        "@z\r\n");
}

TEST(a_jdiff_key_inside_a_block_does_nothing)
{
    M_CHECK_END(
        M_END_SCRIPT, "{'2': {lines: ['x']}, '#1': {lines: ['y']}}",
        M_END_SCRIPT);
}

TEST(an_empty_jdiff_block_removes_the_text)
{
    M_CHECK_END(
        M_END_SCRIPT, "{'4': {lines: []}}",
        "@c255\0\r\n"
        "A1\0\r\n"
        "A2\0\r\n"
        "@w10\0"
        "0\0\r\n"
        "@z\r\n");
}

TEST(ending_jdiff_lines_keep_their_markup)
{
    M_CHECK_END(
        M_END_SCRIPT, "{'4': {lines: ['<c$Reimu:$12345678> \"Hi.\"']}}",
        "@c255\0\r\n"
        "A1\0\r\n"
        "A2\0\r\n"
        "@w10\0"
        "0\0\r\n"
        "<c$Reimu:$12345678> \"Hi.\"\r\n"
        "@z\r\n");
}

// A synthetic dialogue format: opcode 0 ends a script, 3 is a line and 8
// a nameplate, and a box holds at most two lines.
enum {
    M_OP_END = 0,
    M_OP_LINE = 3,
    M_OP_NAMEPLATE = 8,
};

static bool M_IsFinal(const uint8_t opcode)
{
    return opcode == M_OP_END;
}

static const THCRAP_MSG_FORMAT m_Format = {
    .line = M_OP_LINE,
    .nameplate = M_OP_NAMEPLATE,
    .line_count = 2,
    .is_final = M_IsFinal,
};

static MSG_SCRIPT m_Script;

static void M_AddInstr(
    const int32_t time, const uint8_t opcode, const int16_t index,
    const char *const text)
{
    m_Script.instrs = Mem_ReallocArr(
        m_Script.instrs, (size_t)(m_Script.count + 1), sizeof(MSG_INSTR));
    m_Script.instrs[m_Script.count] = (MSG_INSTR) {
        .time = time,
        .opcode = opcode,
        .index = index,
        .text = text != nullptr ? Str_Dup(text) : nullptr,
    };
    m_Script.count++;
}

static void M_Line(const int32_t time, const int16_t index, const char *text)
{
    M_AddInstr(time, M_OP_LINE, index, text);
}

static void M_Nameplate(
    const int32_t time, const int16_t index, const char *const text)
{
    M_AddInstr(time, M_OP_NAMEPLATE, index, text);
}

static void M_End(const int32_t time)
{
    M_AddInstr(time, M_OP_END, 0, nullptr);
}

static void M_Teardown(void)
{
    for (int32_t i = 0; i < m_Script.count; i++) {
        Mem_Free(m_Script.instrs[i].text);
    }
    Mem_Free(m_Script.instrs);
    memset(&m_Script, 0, sizeof(m_Script));
}

static void M_ApplyMsgAs(const char *const diff, const THCRAP_MSG_FORMAT format)
{
    ARENA arena;
    Arena_Create(&arena, "test", 1 << 16);
    JSON_VALUE *tree = nullptr;
    CHECK(Result_Log(
        Json_Parse(diff, strlen(diff), Arena_Allocator(&arena), &tree),
        LOG_LEVEL_ERROR));
    ThcrapScriptDiff_ApplyMsg(&m_Script, 1, tree, format);
    Arena_Free(&arena);
}

static void M_ApplyMsg(const char *const diff)
{
    M_ApplyMsgAs(diff, m_Format);
}

static MSG_INSTR *M_FindLine(const int32_t time, const int16_t index)
{
    for (int32_t i = 0; i < m_Script.count; i++) {
        MSG_INSTR *const instr = &m_Script.instrs[i];
        if (instr->time == time && instr->opcode == M_OP_LINE
            && instr->index == index) {
            return instr;
        }
    }
    return nullptr;
}

TEST(a_jdiff_replaces_the_lines_of_a_box)
{
    M_Line(10, 0, "a");
    M_Line(10, 1, "b");
    M_End(10);
    M_ApplyMsg("{'0': {'10_0': {lines: ['One', 'Two']}}}");
    CHECK_EQ_STR(M_FindLine(10, 0)->text, "One");
    CHECK_EQ_STR(M_FindLine(10, 1)->text, "Two");
    M_Teardown();
}

TEST(a_jdiff_box_can_be_a_bare_array)
{
    M_Line(10, 0, "a");
    M_End(10);
    M_ApplyMsg("{'0': {'10_0': ['One']}}");
    CHECK_EQ_STR(M_FindLine(10, 0)->text, "One");
    M_Teardown();
}

TEST(fewer_jdiff_lines_delete_the_extra_lines)
{
    M_Line(10, 0, "a");
    M_Line(10, 1, "b");
    M_End(10);
    M_ApplyMsg("{'0': {'10_0': ['One']}}");
    CHECK_EQ_STR(M_FindLine(10, 0)->text, "One");
    CHECK(M_FindLine(10, 1) == nullptr);
    M_Teardown();
}

TEST(more_jdiff_lines_add_lines_after_the_box)
{
    M_Line(10, 0, "a");
    M_End(10);
    M_ApplyMsg("{'0': {'10_0': ['One', 'Two']}}");
    CHECK_EQ_STR(M_FindLine(10, 0)->text, "One");
    CHECK_EQ_STR(M_FindLine(10, 1)->text, "Two");
    M_Teardown();
}

TEST(jdiff_lines_past_the_format_line_count_are_dropped)
{
    M_Line(10, 0, "a");
    M_End(10);
    M_ApplyMsg("{'0': {'10_0': ['One', 'Two', 'Three']}}");
    CHECK_EQ_STR(M_FindLine(10, 0)->text, "One");
    CHECK_EQ_STR(M_FindLine(10, 1)->text, "Two");
    CHECK(M_FindLine(10, 2) == nullptr);
    M_Teardown();
}

TEST(a_jdiff_nameplate_takes_its_h1_key)
{
    M_Nameplate(10, 0, "a");
    M_Line(10, 0, "a");
    M_End(10);
    M_ApplyMsg("{'0': {'10_h1_0': ['Rumia'], '10_0': ['Line']}}");
    for (int32_t i = 0; i < m_Script.count; i++) {
        if (m_Script.instrs[i].opcode == M_OP_NAMEPLATE) {
            CHECK_EQ_STR(m_Script.instrs[i].text, "Rumia");
        }
    }
    CHECK_EQ_STR(M_FindLine(10, 0)->text, "Line");
    M_Teardown();
}

TEST(jdiff_boxes_count_within_a_time_code)
{
    M_Line(10, 0, "a");
    M_Nameplate(10, 0, "x"); // keeps the box counter advancing
    M_Line(10, 0, "a");
    M_End(10);
    M_ApplyMsg("{'0': {'10_0': ['A'], '10_1': ['B']}}");
    CHECK_EQ_STR(m_Script.instrs[0].text, "A");
    CHECK_EQ_STR(m_Script.instrs[2].text, "B");
    M_Teardown();
}

// thcrap counts each line of a box that the jdiff does not translate, so
// the box after an untranslated box of two lines is box 2.
TEST(an_untranslated_line_counts_as_a_box)
{
    M_Line(10, 0, "a");
    M_Line(10, 1, "b");
    M_Line(10, 0, "c");
    M_End(10);
    M_ApplyMsg("{'0': {'10_2': ['Z']}}");
    CHECK_EQ_STR(m_Script.instrs[0].text, "a");
    CHECK_EQ_STR(m_Script.instrs[1].text, "b");
    CHECK_EQ_STR(m_Script.instrs[2].text, "Z");
    M_Teardown();
}

TEST(a_new_time_code_counts_its_boxes_from_0)
{
    M_Line(10, 0, "a");
    M_Line(11, 0, "a");
    M_End(11);
    M_ApplyMsg("{'0': {'10_0': ['A'], '11_0': ['B']}}");
    CHECK_EQ_STR(M_FindLine(10, 0)->text, "A");
    CHECK_EQ_STR(M_FindLine(11, 0)->text, "B");
    M_Teardown();
}

TEST(dialogue_jdiff_lines_keep_their_markup)
{
    M_Line(10, 0, "a");
    M_End(10);
    M_ApplyMsg("{'0': {'10_0': ['<c$Rumia$x> says \"hi\"']}}");
    CHECK_EQ_STR(M_FindLine(10, 0)->text, "<c$Rumia$x> says \"hi\"");
    M_Teardown();
}

TEST(dialogue_jdiff_lines_keep_their_notes)
{
    M_Line(10, 0, "a");
    M_End(10);
    M_ApplyMsg("{'0': {'10_0': ['<c$Rumia$x> says\\u0014a note']}}");
    CHECK_EQ_STR(
        M_FindLine(10, 0)->text,
        "<c$Rumia$x> says\x14"
        "a note");
    M_Teardown();
}

TEST(the_first_jdiff_line_of_a_note_hides_it)
{
    M_Line(10, 0, "a");
    M_End(10);
    M_ApplyMsg("{'0': {'10_0': ['One\\u0014A note']}}");
    CHECK(!M_FindLine(10, 0)->removes_note);
    M_Teardown();
}

TEST(a_line_after_a_note_box_hides_it)
{
    M_Line(10, 0, "a");
    M_Line(10, 1, "b");
    M_Line(20, 0, "a");
    M_End(20);
    M_ApplyMsg(
        "{'0': {'10_0': ['One', 'Two\\u0014A note'], '20_0': ['Three']}}");
    CHECK(!M_FindLine(10, 1)->removes_note);
    CHECK(M_FindLine(20, 0)->removes_note);
    M_Teardown();
}

TEST(a_jdiff_for_another_script_changes_nothing)
{
    M_Line(10, 0, "a");
    M_End(10);
    M_ApplyMsg("{'1': {'10_0': ['One']}}");
    CHECK_EQ_STR(M_FindLine(10, 0)->text, "a");
    M_Teardown();
}

// th08's dialogue format as thcrap's msg08 gives it: 16 is an auto line,
// 4 and 15 end a box of them, and nameplates have no text.
enum {
    M_OP_WAIT = 4,
    M_OP_SPEAKER = 15,
    M_OP_AUTO_LINE = 16,
};

static bool M_IsAutoLine(const uint8_t opcode)
{
    return opcode == M_OP_AUTO_LINE;
}

static bool M_IsAutoEnd(const uint8_t opcode)
{
    return opcode == M_OP_WAIT || opcode == M_OP_SPEAKER;
}

static const THCRAP_MSG_FORMAT m_AutoFormat = {
    .line = M_OP_LINE,
    .nameplate = THCRAP_MSG_NO_OPCODE,
    .line_count = 2,
    .is_final = M_IsFinal,
    .is_auto_line = M_IsAutoLine,
    .is_auto_end = M_IsAutoEnd,
};

// Holds an instruction that a test expects: its opcode and its text, or
// nullptr for none.
typedef struct {
    uint8_t opcode;
    const char *text;
} M_EXPECTED;

// Checks that the script's instructions are the count of expected, in
// order.
static void M_CheckInstrs(const M_EXPECTED *const expected, const int32_t count)
{
    CHECK_EQ_INT(m_Script.count, count);
    for (int32_t i = 0; i < count && i < m_Script.count; i++) {
        CHECK_EQ_INT(m_Script.instrs[i].opcode, expected[i].opcode);
        if (expected[i].text == nullptr) {
            CHECK(m_Script.instrs[i].text == nullptr);
        } else {
            CHECK_EQ_STR(m_Script.instrs[i].text, expected[i].text);
        }
    }
}

TEST(auto_lines_fill_the_boxes_that_auto_ends_close)
{
    M_AddInstr(10, M_OP_SPEAKER, 0, nullptr);
    M_AddInstr(10, M_OP_AUTO_LINE, 0, "a");
    M_AddInstr(10, M_OP_AUTO_LINE, 0, "b");
    M_AddInstr(10, M_OP_WAIT, 0, nullptr);
    M_AddInstr(10, M_OP_AUTO_LINE, 0, "c");
    M_End(10);
    M_ApplyMsgAs("{'0': {'10_0': ['A', 'B'], '10_1': ['C']}}", m_AutoFormat);
    static const M_EXPECTED expected[] = {
        { M_OP_SPEAKER, nullptr }, { M_OP_AUTO_LINE, "A" },
        { M_OP_AUTO_LINE, "B" },   { M_OP_WAIT, nullptr },
        { M_OP_AUTO_LINE, "C" },   { M_OP_END, nullptr },
    };
    M_CheckInstrs(expected, ARRAY_SIZE(expected));
    M_Teardown();
}

TEST(more_jdiff_lines_add_auto_lines_before_the_auto_end)
{
    M_AddInstr(10, M_OP_AUTO_LINE, 0, "a");
    M_AddInstr(10, M_OP_WAIT, 0, nullptr);
    M_End(10);
    M_ApplyMsgAs("{'0': {'10_0': ['A', 'B', 'C']}}", m_AutoFormat);
    static const M_EXPECTED expected[] = {
        { M_OP_AUTO_LINE, "A" },
        { M_OP_AUTO_LINE, "B" },
        { M_OP_WAIT, nullptr },
        { M_OP_END, nullptr },
    };
    M_CheckInstrs(expected, ARRAY_SIZE(expected));
    M_Teardown();
}

TEST(fewer_jdiff_lines_delete_auto_lines)
{
    M_AddInstr(10, M_OP_AUTO_LINE, 0, "a");
    M_AddInstr(10, M_OP_AUTO_LINE, 0, "b");
    M_AddInstr(10, M_OP_WAIT, 0, nullptr);
    M_AddInstr(10, M_OP_AUTO_LINE, 0, "c");
    M_End(10);
    M_ApplyMsgAs("{'0': {'10_0': ['A'], '10_1': ['C']}}", m_AutoFormat);
    static const M_EXPECTED expected[] = {
        { M_OP_AUTO_LINE, "A" },
        { M_OP_WAIT, nullptr },
        { M_OP_AUTO_LINE, "C" },
        { M_OP_END, nullptr },
    };
    M_CheckInstrs(expected, ARRAY_SIZE(expected));
    M_Teardown();
}

TEST(an_auto_end_after_a_line_keeps_its_box_open)
{
    M_Line(10, 0, "a");
    M_AddInstr(10, M_OP_WAIT, 0, nullptr);
    M_Line(10, 1, "b");
    M_End(10);
    M_ApplyMsgAs("{'0': {'10_0': ['A', 'B']}}", m_AutoFormat);
    CHECK_EQ_STR(M_FindLine(10, 0)->text, "A");
    CHECK_EQ_STR(M_FindLine(10, 1)->text, "B");
    M_Teardown();
}

TEST(an_auto_line_after_a_line_starts_its_own_box)
{
    M_Line(10, 0, "a");
    M_AddInstr(10, M_OP_WAIT, 0, nullptr);
    M_Line(11, 1, "b");
    M_AddInstr(11, M_OP_WAIT, 0, nullptr);
    M_AddInstr(12, M_OP_AUTO_LINE, 0, "c");
    M_End(12);
    M_ApplyMsgAs("{'0': {'10_0': ['A', 'B'], '12_0': ['C']}}", m_AutoFormat);
    CHECK_EQ_STR(M_FindLine(10, 0)->text, "A");
    CHECK_EQ_STR(M_FindLine(11, 1)->text, "B");
    static const M_EXPECTED expected[] = {
        { M_OP_LINE, "A" },     { M_OP_WAIT, nullptr },  { M_OP_LINE, "B" },
        { M_OP_WAIT, nullptr }, { M_OP_AUTO_LINE, "C" }, { M_OP_END, nullptr },
    };
    M_CheckInstrs(expected, ARRAY_SIZE(expected));
    M_Teardown();
}

static uint8_t *M_ApplyMsg09(
    const uint8_t *const original, const size_t size, const char *const diff,
    size_t *const patched_size, bool *const ok)
{
    ARENA arena;
    Arena_Create(&arena, "msg09 test", 1 << 16);
    JSON_VALUE *tree = nullptr;
    CHECK(Result_Log(
        Json_Parse(diff, strlen(diff), Arena_Allocator(&arena), &tree),
        LOG_LEVEL_ERROR));
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, "patched.msg");
    *ok = Result_Ignore(ThcrapMsg09_Write(original, size, tree, &writer));
    uint8_t *const bytes = Writer_TakeBuffer(&writer, patched_size);
    Result_Ignore(Writer_Close(&writer));
    Arena_Free(&arena);
    return bytes;
}

TEST(th09_preserves_weights_absent_scripts_and_opaque_arguments)
{
    size_t size;
    bool ok;
    uint8_t *const patched =
        M_ApplyMsg09(m_Msg09Fixture, sizeof(m_Msg09Fixture), "{}", &size, &ok);
    CHECK(ok);
    CHECK(size == sizeof(m_Msg09Fixture));
    CHECK(memcmp(patched, m_Msg09Fixture, size) == 0);
    Mem_Free(patched);
}

TEST(th09_adds_and_deletes_auto_lines_without_changing_other_instructions)
{
    size_t size;
    bool ok;
    uint8_t *const patched = M_ApplyMsg09(
        m_Msg09Fixture, sizeof(m_Msg09Fixture),
        "{'0': {'10_0': ['One', 'Two'], '20_0': []}}", &size, &ok);
    CHECK(ok);
    CHECK(memcmp(patched, m_Msg09Fixture, 27) == 0);
    READER reader;
    Reader_OpenBuffer(&reader, patched, size, nullptr);
    Reader_Seek(&reader, 27);
    const char *const lines[] = {
        "\x15"
        "One",
        "Two",
    };
    for (size_t line = 0; line < ARRAY_SIZE(lines); line++) {
        CHECK_EQ_INT(Reader_ReadU16(&reader), 10);
        CHECK_EQ_INT(Reader_ReadU8(&reader), 16);
        const uint8_t length = Reader_ReadU8(&reader);
        CHECK_EQ_INT(length, strlen(lines[line]) + 1);
        uint8_t key = 0x77;
        uint8_t step = 7;
        for (size_t i = 0; i < length; i++) {
            CHECK_EQ_INT(Reader_ReadU8(&reader) ^ key, lines[line][i]);
            key = (uint8_t)(key + step);
            step = (uint8_t)(step + 0x10);
        }
    }
    const uint8_t tail[] = {
        10, 0, 4, 4, 60, 0, 0, 0, 20, 0, 4, 4, 60, 0, 0, 0, 20, 0, 0, 0,
    };
    CHECK_EQ_INT(Reader_Remaining(&reader), sizeof(tail));
    uint8_t actual[sizeof(tail)];
    Reader_ReadBytes(&reader, actual, sizeof(actual));
    CHECK(memcmp(actual, tail, sizeof(tail)) == 0);
    Reader_Close(&reader);
    Mem_Free(patched);
}

TEST(th09_rejects_bad_offsets_and_unterminated_text)
{
    uint8_t original[sizeof(m_Msg09Fixture)];
    memcpy(original, m_Msg09Fixture, sizeof(original));
    size_t size;
    bool ok;
    original[4] = 19;
    uint8_t *patched =
        M_ApplyMsg09(original, sizeof(original), "{}", &size, &ok);
    CHECK(!ok);
    Mem_Free(patched);
    original[4] = 20;
    original[32] = 0;
    patched = M_ApplyMsg09(original, sizeof(original), "{}", &size, &ok);
    CHECK(!ok);
    Mem_Free(patched);
}
