#include "tests/stg/msg09_fixture.h"
#include "tests/test.h"

#include "core/base/array.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/io/reader.h"
#include "stg/translator/script.h"

#include <string.h>

static TRANSLATION_FILE m_File = { .path = "test.msg" };

static void M_AddEdit(
    const TRANSLATION_EDIT_KIND kind, const char *const key,
    const char *const text)
{
    if (m_File.edits.allocator == nullptr) {
        Array_Create(&m_File.edits, &g_HeapAllocator);
    }
    const TRANSLATION_EDIT edit = {
        .kind = kind,
        .key = key,
        .replace.text = text,
    };
    Array_Append(&m_File.edits, edit);
}

// Adds the [lines] edit key = text, or key = false when text is nullptr.
static void M_EditLine(const char *const key, const char *const text)
{
    M_AddEdit(
        text != nullptr ? TRANSLATION_EDIT_REPLACE : TRANSLATION_EDIT_DELETE,
        key, text);
}

static void M_EditName(const char *const key, const char *const text)
{
    M_AddEdit(TRANSLATION_EDIT_NAME, key, text);
}

// Returns script with the edits applied, as a new string.
static char *M_ApplyEnd(const char *const script, const size_t size)
{
    size_t edited_size;
    uint8_t *const edited = TranslatorScript_ApplyEnd(
        (const uint8_t *)script, size, &m_File, &edited_size);
    char *const text = Mem_AllocZ(edited_size + 1);
    memcpy(text, edited, edited_size);
    Mem_Free(edited);
    Array_Free(&m_File.edits);
    memset(&m_File.edits, 0, sizeof(m_File.edits));
    return text;
}

static void M_CheckEnd(
    const char *const script, const size_t size, const char *const expected,
    const size_t expected_size)
{
    char *const text = M_ApplyEnd(script, size);
    CHECK(memcmp(text, expected, expected_size) == 0);
    CHECK(text[expected_size] == '\0');
    Mem_Free(text);
}

#define M_CHECK_END(script_, expected_)                                        \
    M_CheckEnd(script_, sizeof(script_) - 1, expected_, sizeof(expected_) - 1)

#define M_END_SCRIPT                                                           \
    "@c255\0\r\n"                                                              \
    "A1\0\r\n"                                                                 \
    "A2\0\r\n"                                                                 \
    "@w10\0"                                                                   \
    "0\0\r\n"                                                                  \
    "B1\0\r\n"                                                                 \
    "@z\r\n"

TEST(ending_lines_replace_the_text_block_their_line_starts)
{
    M_EditLine("1.0", "One");
    M_EditLine("1.1", "Two");
    M_EditLine("1.2", "Three");
    M_CHECK_END(
        M_END_SCRIPT,
        "@c255\0\r\n"
        "One\r\nTwo\r\nThree\r\n"
        "@w10\0"
        "0\0\r\n"
        "B1\0\r\n"
        "@z\r\n");
}

TEST(ending_lines_count_the_command_lines)
{
    M_EditLine("4.0", "Bee");
    M_CHECK_END(
        M_END_SCRIPT,
        "@c255\0\r\n"
        "A1\0\r\n"
        "A2\0\r\n"
        "@w10\0"
        "0\0\r\n"
        "Bee\r\n"
        "@z\r\n");
}

TEST(an_ending_line_inside_a_block_does_nothing)
{
    M_EditLine("2.0", "x");
    M_CHECK_END(M_END_SCRIPT, M_END_SCRIPT);
}

TEST(a_deleted_ending_block_removes_the_text)
{
    M_EditLine("4.0", nullptr);
    M_CHECK_END(
        M_END_SCRIPT,
        "@c255\0\r\n"
        "A1\0\r\n"
        "A2\0\r\n"
        "@w10\0"
        "0\0\r\n"
        "@z\r\n");
}

TEST(ending_lines_keep_their_markup)
{
    M_EditLine("4.0", "<c$Reimu:$12345678> \"Hi.\"");
    M_CHECK_END(
        M_END_SCRIPT,
        "@c255\0\r\n"
        "A1\0\r\n"
        "A2\0\r\n"
        "@w10\0"
        "0\0\r\n"
        "<c$Reimu:$12345678> \"Hi.\"\r\n"
        "@z\r\n");
}

TEST(no_edits_keep_the_ending)
{
    size_t size;
    uint8_t *const edited = TranslatorScript_ApplyEnd(
        (const uint8_t *)M_END_SCRIPT, sizeof(M_END_SCRIPT) - 1, nullptr,
        &size);
    CHECK_EQ_INT((int32_t)size, (int32_t)sizeof(M_END_SCRIPT) - 1);
    CHECK(memcmp(edited, M_END_SCRIPT, size) == 0);
    Mem_Free(edited);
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

static const TRANSLATOR_SCRIPT_MSG_FORMAT m_Format = {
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

static void M_ApplyMsgAs(const TRANSLATOR_SCRIPT_MSG_FORMAT format)
{
    TranslatorScript_ApplyMsg(&m_Script, 1, &m_File, format);
    Array_Free(&m_File.edits);
    memset(&m_File, 0, sizeof(m_File));
}

static void M_ApplyMsg(void)
{
    M_ApplyMsgAs(m_Format);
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

TEST(an_edit_replaces_the_lines_of_a_box)
{
    M_Line(10, 0, "a");
    M_Line(10, 1, "b");
    M_End(10);
    M_EditLine("0.10.0.0", "One");
    M_EditLine("0.10.0.1", "Two");
    M_ApplyMsg();
    CHECK_EQ_STR(M_FindLine(10, 0)->text, "One");
    CHECK_EQ_STR(M_FindLine(10, 1)->text, "Two");
    M_Teardown();
}

TEST(fewer_edit_lines_delete_the_extra_lines)
{
    M_Line(10, 0, "a");
    M_Line(10, 1, "b");
    M_End(10);
    M_EditLine("0.10.0.0", "One");
    M_ApplyMsg();
    CHECK_EQ_STR(M_FindLine(10, 0)->text, "One");
    CHECK(M_FindLine(10, 1) == nullptr);
    M_Teardown();
}

TEST(more_edit_lines_add_lines_after_the_box)
{
    M_Line(10, 0, "a");
    M_End(10);
    M_EditLine("0.10.0.0", "One");
    M_EditLine("0.10.0.1", "Two");
    M_ApplyMsg();
    CHECK_EQ_STR(M_FindLine(10, 0)->text, "One");
    CHECK_EQ_STR(M_FindLine(10, 1)->text, "Two");
    M_Teardown();
}

TEST(edit_lines_past_the_format_line_count_are_dropped)
{
    M_Line(10, 0, "a");
    M_End(10);
    M_EditLine("0.10.0.0", "One");
    M_EditLine("0.10.0.1", "Two");
    M_EditLine("0.10.0.2", "Three");
    M_ApplyMsg();
    CHECK_EQ_STR(M_FindLine(10, 0)->text, "One");
    CHECK_EQ_STR(M_FindLine(10, 1)->text, "Two");
    CHECK(M_FindLine(10, 2) == nullptr);
    M_Teardown();
}

TEST(ruby_edit_lines_take_no_place_in_the_box)
{
    M_Line(10, 0, "a");
    M_End(10);
    M_EditLine("0.10.0.0", "One");
    M_EditLine("0.10.0.1", "|\t\t,\tTwo\t,2");
    M_EditLine("0.10.0.2", "Two");
    M_ApplyMsg();
    CHECK_EQ_STR(M_FindLine(10, 1)->text, "|\t\t,\tTwo\t,2");
    CHECK_EQ_STR(M_FindLine(10, 2)->text, "Two");
    M_Teardown();
}

TEST(a_missing_edit_line_keeps_its_place_in_the_box)
{
    M_Line(10, 0, "a");
    M_End(10);
    M_EditLine("0.10.0.0", "One");
    M_EditLine("0.10.0.2", "Three");
    M_ApplyMsg();
    CHECK_EQ_STR(M_FindLine(10, 0)->text, "One");
    CHECK(M_FindLine(10, 2) == nullptr);
    M_Teardown();
}

TEST(an_edit_nameplate_takes_its_h1_key)
{
    M_Nameplate(10, 0, "a");
    M_Line(10, 0, "a");
    M_End(10);
    M_EditName("0.10.0.0", "Rumia");
    M_EditLine("0.10.0.0", "Line");
    M_ApplyMsg();
    for (int32_t i = 0; i < m_Script.count; i++) {
        if (m_Script.instrs[i].opcode == M_OP_NAMEPLATE) {
            CHECK_EQ_STR(m_Script.instrs[i].text, "Rumia");
        }
    }
    CHECK_EQ_STR(M_FindLine(10, 0)->text, "Line");
    M_Teardown();
}

TEST(edit_boxes_count_within_a_time_code)
{
    M_Line(10, 0, "a");
    M_Nameplate(10, 0, "x"); // keeps the box counter advancing
    M_Line(10, 0, "a");
    M_End(10);
    M_EditLine("0.10.0.0", "A");
    M_EditLine("0.10.1.0", "B");
    M_ApplyMsg();
    CHECK_EQ_STR(m_Script.instrs[0].text, "A");
    CHECK_EQ_STR(m_Script.instrs[2].text, "B");
    M_Teardown();
}

// Each line of a box that the edits do not translate counts as a box, so
// the box after an untranslated box of two lines is box 2.
TEST(an_untranslated_line_counts_as_a_box)
{
    M_Line(10, 0, "a");
    M_Line(10, 1, "b");
    M_Line(10, 0, "c");
    M_End(10);
    M_EditLine("0.10.2.0", "Z");
    M_ApplyMsg();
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
    M_EditLine("0.10.0.0", "A");
    M_EditLine("0.11.0.0", "B");
    M_ApplyMsg();
    CHECK_EQ_STR(M_FindLine(10, 0)->text, "A");
    CHECK_EQ_STR(M_FindLine(11, 0)->text, "B");
    M_Teardown();
}

TEST(dialogue_edit_lines_keep_their_markup)
{
    M_Line(10, 0, "a");
    M_End(10);
    M_EditLine("0.10.0.0", "<c$Rumia$x> says \"hi\"");
    M_ApplyMsg();
    CHECK_EQ_STR(M_FindLine(10, 0)->text, "<c$Rumia$x> says \"hi\"");
    M_Teardown();
}

TEST(dialogue_edit_lines_keep_their_notes)
{
    M_Line(10, 0, "a");
    M_End(10);
    M_EditLine(
        "0.10.0.0",
        "<c$Rumia$x> says\x14"
        "a note");
    M_ApplyMsg();
    CHECK_EQ_STR(
        M_FindLine(10, 0)->text,
        "<c$Rumia$x> says\x14"
        "a note");
    M_Teardown();
}

TEST(the_first_edit_line_of_a_note_hides_it)
{
    M_Line(10, 0, "a");
    M_End(10);
    M_EditLine(
        "0.10.0.0",
        "One\x14"
        "A note");
    M_ApplyMsg();
    CHECK(!M_FindLine(10, 0)->removes_note);
    M_Teardown();
}

TEST(a_line_after_a_note_box_hides_it)
{
    M_Line(10, 0, "a");
    M_Line(10, 1, "b");
    M_Line(20, 0, "a");
    M_End(20);
    M_EditLine("0.10.0.0", "One");
    M_EditLine(
        "0.10.0.1",
        "Two\x14"
        "A note");
    M_EditLine("0.20.0.0", "Three");
    M_ApplyMsg();
    CHECK(!M_FindLine(10, 1)->removes_note);
    CHECK(M_FindLine(20, 0)->removes_note);
    M_Teardown();
}

TEST(an_edit_for_another_script_changes_nothing)
{
    M_Line(10, 0, "a");
    M_End(10);
    M_EditLine("1.10.0.0", "One");
    M_ApplyMsg();
    CHECK_EQ_STR(M_FindLine(10, 0)->text, "a");
    M_Teardown();
}

// th08's dialogue format: 16 is an auto line,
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

static const TRANSLATOR_SCRIPT_MSG_FORMAT m_AutoFormat = {
    .line = M_OP_LINE,
    .nameplate = TRANSLATOR_SCRIPT_NO_OPCODE,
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
    M_EditLine("0.10.0.0", "A");
    M_EditLine("0.10.0.1", "B");
    M_EditLine("0.10.1.0", "C");
    M_ApplyMsgAs(m_AutoFormat);
    static const M_EXPECTED expected[] = {
        { M_OP_SPEAKER, nullptr }, { M_OP_AUTO_LINE, "A" },
        { M_OP_AUTO_LINE, "B" },   { M_OP_WAIT, nullptr },
        { M_OP_AUTO_LINE, "C" },   { M_OP_END, nullptr },
    };
    M_CheckInstrs(expected, ARRAY_SIZE(expected));
    M_Teardown();
}

TEST(more_edit_lines_add_auto_lines_before_the_auto_end)
{
    M_AddInstr(10, M_OP_AUTO_LINE, 0, "a");
    M_AddInstr(10, M_OP_WAIT, 0, nullptr);
    M_End(10);
    M_EditLine("0.10.0.0", "A");
    M_EditLine("0.10.0.1", "B");
    M_EditLine("0.10.0.2", "C");
    M_ApplyMsgAs(m_AutoFormat);
    static const M_EXPECTED expected[] = {
        { M_OP_AUTO_LINE, "A" },
        { M_OP_AUTO_LINE, "B" },
        { M_OP_WAIT, nullptr },
        { M_OP_END, nullptr },
    };
    M_CheckInstrs(expected, ARRAY_SIZE(expected));
    M_Teardown();
}

TEST(fewer_edit_lines_delete_auto_lines)
{
    M_AddInstr(10, M_OP_AUTO_LINE, 0, "a");
    M_AddInstr(10, M_OP_AUTO_LINE, 0, "b");
    M_AddInstr(10, M_OP_WAIT, 0, nullptr);
    M_AddInstr(10, M_OP_AUTO_LINE, 0, "c");
    M_End(10);
    M_EditLine("0.10.0.0", "A");
    M_EditLine("0.10.1.0", "C");
    M_ApplyMsgAs(m_AutoFormat);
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
    M_EditLine("0.10.0.0", "A");
    M_EditLine("0.10.0.1", "B");
    M_ApplyMsgAs(m_AutoFormat);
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
    M_EditLine("0.10.0.0", "A");
    M_EditLine("0.10.0.1", "B");
    M_EditLine("0.12.0.0", "C");
    M_ApplyMsgAs(m_AutoFormat);
    CHECK_EQ_STR(M_FindLine(10, 0)->text, "A");
    CHECK_EQ_STR(M_FindLine(11, 1)->text, "B");
    static const M_EXPECTED expected[] = {
        { M_OP_LINE, "A" },     { M_OP_WAIT, nullptr },  { M_OP_LINE, "B" },
        { M_OP_WAIT, nullptr }, { M_OP_AUTO_LINE, "C" }, { M_OP_END, nullptr },
    };
    M_CheckInstrs(expected, ARRAY_SIZE(expected));
    M_Teardown();
}

// th08's dialogue format, with 25 left out of edited scripts as a
// game leaves out its text offset.
enum {
    M_OP_TEXT_OFFSET = 25,
};

static bool M_IsDeleted(const uint8_t opcode)
{
    return opcode == M_OP_TEXT_OFFSET;
}

static const TRANSLATOR_SCRIPT_MSG_FORMAT m_DeletingFormat = {
    .line = M_OP_LINE,
    .nameplate = TRANSLATOR_SCRIPT_NO_OPCODE,
    .line_count = 2,
    .is_final = M_IsFinal,
    .is_auto_line = M_IsAutoLine,
    .is_auto_end = M_IsAutoEnd,
    .is_deleted = M_IsDeleted,
};

TEST(an_edited_script_loses_its_deleted_instructions)
{
    M_AddInstr(10, M_OP_AUTO_LINE, 0, "a");
    M_AddInstr(10, M_OP_TEXT_OFFSET, 0, nullptr);
    M_AddInstr(10, M_OP_AUTO_LINE, 0, "b");
    M_AddInstr(10, M_OP_WAIT, 0, nullptr);
    M_AddInstr(20, M_OP_TEXT_OFFSET, 0, nullptr);
    M_End(20);
    M_EditLine("0.10.0.0", "A");
    M_EditLine("0.10.0.1", "B");
    M_ApplyMsgAs(m_DeletingFormat);
    static const M_EXPECTED expected[] = {
        { M_OP_AUTO_LINE, "A" },
        { M_OP_AUTO_LINE, "B" },
        { M_OP_WAIT, nullptr },
        { M_OP_END, nullptr },
    };
    M_CheckInstrs(expected, ARRAY_SIZE(expected));
    M_Teardown();
}

TEST(a_script_without_edits_keeps_its_deleted_instructions)
{
    M_AddInstr(10, M_OP_AUTO_LINE, 0, "a");
    M_AddInstr(10, M_OP_TEXT_OFFSET, 0, nullptr);
    M_End(10);
    M_EditLine("1.10.0.0", "A");
    M_ApplyMsgAs(m_DeletingFormat);
    static const M_EXPECTED expected[] = {
        { M_OP_AUTO_LINE, "a" },
        { M_OP_TEXT_OFFSET, nullptr },
        { M_OP_END, nullptr },
    };
    M_CheckInstrs(expected, ARRAY_SIZE(expected));
    M_Teardown();
}

static const uint8_t m_Msg09Fixture[] = { MSG09_FIXTURE_BYTES };

// th09's dialogue format, as the fixture has it: opcode 16 is an auto line,
// 4 an auto end.
static bool M_IsCipheredLine(const uint8_t opcode)
{
    return opcode == 16;
}

static bool M_IsCipheredEnd(const uint8_t opcode)
{
    return opcode == 4 || opcode == 15;
}

static const TRANSLATOR_SCRIPT_MSG_FORMAT m_CipheredFormat = {
    .line = TRANSLATOR_SCRIPT_NO_OPCODE,
    .nameplate = TRANSLATOR_SCRIPT_NO_OPCODE,
    .line_count = 2,
    .is_final = M_IsFinal,
    .is_auto_line = M_IsCipheredLine,
    .is_auto_end = M_IsCipheredEnd,
};

// Applies the edits of m_File to the size bytes of data, and clears them.
static RESULT M_ApplyCiphered(
    const uint8_t *const data, const size_t size, uint8_t **const out,
    size_t *const out_size)
{
    const RESULT result = TranslatorScript_ApplyCipheredMsg(
        data, size, &m_File, m_CipheredFormat, out, out_size);
    Array_Free(&m_File.edits);
    memset(&m_File, 0, sizeof(m_File));
    return result;
}

TEST(ciphered_msg_without_edits_keeps_its_bytes)
{
    uint8_t *edited = nullptr;
    size_t size = 0;
    CHECK(Result_Ignore(M_ApplyCiphered(
        m_Msg09Fixture, sizeof(m_Msg09Fixture), &edited, &size)));
    CHECK_EQ_INT(size, sizeof(m_Msg09Fixture));
    CHECK(edited != nullptr && memcmp(edited, m_Msg09Fixture, size) == 0);
    Mem_Free(edited);
}

TEST(ciphered_msg_edits_add_and_delete_auto_lines)
{
    M_EditLine("0.10.0.0", "One");
    M_EditLine("0.10.0.1", "Two");
    M_EditLine("0.20.0.0", nullptr);
    uint8_t *edited = nullptr;
    size_t size = 0;
    CHECK(Result_Ignore(M_ApplyCiphered(
        m_Msg09Fixture, sizeof(m_Msg09Fixture), &edited, &size)));
    CHECK(memcmp(edited, m_Msg09Fixture, 27) == 0);
    READER reader;
    Reader_OpenBuffer(&reader, edited, size, nullptr);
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
    Mem_Free(edited);
}

TEST(ciphered_msg_rejects_bad_offsets_and_unterminated_text)
{
    uint8_t original[sizeof(m_Msg09Fixture)];
    memcpy(original, m_Msg09Fixture, sizeof(original));
    uint8_t *edited = nullptr;
    size_t size = 0;
    original[4] = 19;
    CHECK(!Result_Ignore(
        M_ApplyCiphered(original, sizeof(original), &edited, &size)));
    CHECK(edited == nullptr);
    original[4] = 20;
    original[32] = 0;
    CHECK(!Result_Ignore(
        M_ApplyCiphered(original, sizeof(original), &edited, &size)));
    CHECK(edited == nullptr);
}
