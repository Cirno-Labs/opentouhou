#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/th10_data.h"
#include "tests/th10/th10_msg_builder.h"
#include "th10/data.h"
#include "th10/gui/msg.h"
#include "th10/session.h"

#include "core/base/memory.h"
#include "core/host/null.h"

#include <stdio.h>
#include <stdlib.h>

static const TH10_DATA_FILE m_Version = { "th10_0100a.ver", "0100a" };

// Writes the file that b holds as name and reads stage 1's dialogue file
// for character into out. Returns the result.
static RESULT M_Load(
    const char *const case_name, TH10_MSG_BUILDER *const b,
    const char *const name, const int32_t character, GUI_MSG_FILE *const out)
{
    char *const directory = TestDir_Prepare(case_name);
    Th10Data_WriteArchive(directory, &m_Version, 1);
    MsgBuilder_WriteFile(b, directory, name);
    CHECK(Result_Log(Th10Data_Mount(directory), LOG_LEVEL_ERROR));
    const RESULT result = GuiMsg_Load(STAGE_1, character, out);
    Th10Data_Unmount();
    Mem_Free(directory);
    return result;
}

TEST(reads_the_scripts_and_decodes_their_texts)
{
    TH10_MSG_BUILDER b;
    MsgBuilder_Init(&b, 2);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_SHOW_PLAYER, nullptr, 0);
    MsgBuilder_Value(&b, 0, GUI_MSG_OP_PLAYER_FACE, 3);
    MsgBuilder_Text(&b, GUI_MSG_OP_TEXT, "Hello");
    MsgBuilder_Text(&b, GUI_MSG_OP_TEXT, "霊夢");
    MsgBuilder_Value(&b, 30, GUI_MSG_OP_WAIT, 600);
    MsgBuilder_Instr(&b, 40, GUI_MSG_OP_END, nullptr, 0);
    MsgBuilder_NextScript(&b);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_END, nullptr, 0);
    GUI_MSG_FILE file;
    const RESULT loaded =
        M_Load("gui_msg_reads", &b, "st01_00.msg", CHARACTER_REIMU, &file);
    CHECK(Result_Log(loaded, LOG_LEVEL_ERROR));
    CHECK_EQ_INT(file.count, 2);
    const GUI_MSG_SCRIPT *const first = &file.scripts[0];
    CHECK_EQ_INT(first->count, 6);
    CHECK_EQ_INT(first->instrs[0].opcode, GUI_MSG_OP_SHOW_PLAYER);
    CHECK_EQ_INT(first->instrs[1].value, 3);
    CHECK_EQ_STR(first->instrs[2].text, "Hello");
    CHECK_EQ_STR(first->instrs[3].text, "霊夢");
    CHECK_EQ_INT(first->instrs[4].time, 30);
    CHECK_EQ_INT(first->instrs[4].value, 600);
    CHECK_EQ_INT(first->instrs[5].opcode, GUI_MSG_OP_END);
    CHECK_EQ_INT(file.scripts[1].count, 1);
    GuiMsg_Free(&file);
    CHECK_EQ_INT(file.count, 0);
}

TEST(lines_lose_their_translator_note_marks)
{
    TH10_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    MsgBuilder_Text(&b, GUI_MSG_OP_TEXT, "\x15It's hard to see");
    MsgBuilder_Text(&b, GUI_MSG_OP_TEXT, "Autumn\x14Note");
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_END, nullptr, 0);
    GUI_MSG_FILE file;
    const RESULT loaded =
        M_Load("gui_msg_notes", &b, "st01_00.msg", CHARACTER_REIMU, &file);
    CHECK(Result_Log(loaded, LOG_LEVEL_ERROR));
    CHECK_EQ_STR(file.scripts[0].instrs[0].text, "It's hard to see");
    CHECK_EQ_STR(file.scripts[0].instrs[1].text, "Autumn");
    GuiMsg_Free(&file);
}

TEST(cutting_the_note_marks_keeps_the_markup_between_them)
{
    char text[] = "\x15<ts$Reimu>Morning\x14Note";
    GuiMsg_CutNoteMarks(text);
    CHECK_EQ_STR(text, "<ts$Reimu>Morning");
}

TEST(marisa_reads_her_own_file)
{
    TH10_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_END, nullptr, 0);
    GUI_MSG_FILE file;
    const RESULT loaded =
        M_Load("gui_msg_marisa", &b, "st01_01.msg", CHARACTER_MARISA, &file);
    CHECK(Result_Log(loaded, LOG_LEVEL_ERROR));
    CHECK_EQ_INT(file.count, 1);
    GuiMsg_Free(&file);
}

TEST(an_unknown_opcode_fails_and_leaves_the_file_empty)
{
    TH10_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_COUNT, nullptr, 0);
    GUI_MSG_FILE file;
    const RESULT loaded =
        M_Load("gui_msg_bad_opcode", &b, "st01_00.msg", CHARACTER_REIMU, &file);
    CHECK(!IS_OK(loaded));
    CHECK_EQ_INT(file.count, 0);
    CHECK(file.scripts == nullptr);
}

TEST(a_text_without_its_nul_fails)
{
    TH10_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    const uint8_t text[2] = { 'a' ^ 0x77, 'b' ^ 0x7e };
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_TEXT, text, sizeof(text));
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_END, nullptr, 0);
    GUI_MSG_FILE file;
    const RESULT loaded =
        M_Load("gui_msg_no_nul", &b, "st01_00.msg", CHARACTER_REIMU, &file);
    CHECK(!IS_OK(loaded));
    CHECK_EQ_INT(file.count, 0);
}

TEST(every_retail_dialogue_file_reads)
{
    const char *const dir = getenv("TH10_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH10_DATA names no folder of th10 1.00a");
    }
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    int32_t scripts = 0;
    for (int32_t stage = STAGE_1; stage <= STAGE_EXTRA; stage++) {
        for (int32_t c = 0; c < CHARACTER_COUNT; c++) {
            GUI_MSG_FILE file;
            CHECK(Result_Log(GuiMsg_Load(stage, c, &file), LOG_LEVEL_ERROR));
            CHECK(file.count > 0);
            scripts += file.count;
            GuiMsg_Free(&file);
        }
    }
    printf("%d dialogue scripts\n", scripts);
    NullHost_CloseFiles();
}
