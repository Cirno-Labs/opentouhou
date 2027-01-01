#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/test_strings.h"
#include "tests/th11/th11_data.h"
#include "tests/th11/th11_msg_builder.h"
#include "th11/assets/translator/apply.h"
#include "th11/data.h"
#include "th11/gui/msg.h"
#include "th11/session.h"

#include "core/archive.h"
#include "core/base/allocator.h"
#include "core/base/memory.h"
#include "core/text/translation.h"

#include <string.h>

#define M_DIALOGUE_FILE_COUNT 42
#define M_ENDING_FILE_COUNT 13

static const char *const m_EndingFiles[M_ENDING_FILE_COUNT] = {
    "e00.msg", "e01.msg", "e02.msg",   "e03.msg", "e04.msg",
    "e05.msg", "e06.msg", "e07.msg",   "e08.msg", "e09.msg",
    "e10.msg", "e11.msg", "staff.msg",
};

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };

static uint8_t m_Bytes[2048];
static size_t m_Size;

static void M_U32(const size_t at, const uint32_t value)
{
    for (size_t i = 0; i < 4; i++) {
        m_Bytes[at + i] = (uint8_t)(value >> (i * 8));
    }
}

// Takes the file that b holds into m_Bytes, for a test to patch, and
// closes b.
static void M_Finish(TH11_MSG_BUILDER *const b)
{
    size_t size = 0;
    uint8_t *const bytes = MsgBuilder_Build(b, &size);
    CHECK(size <= sizeof(m_Bytes));
    memcpy(m_Bytes, bytes, size);
    m_Size = size;
    Allocator_Free(&g_HeapAllocator, bytes, size);
}

static RESULT M_Load(const size_t size, GUI_MSG_FILE *const file)
{
    char *const directory = TestDir_Prepare("th11_gui_msg");
    const SESSION_STAGE_ROUTE *const route = Session_GetStageRoute(STAGE_1);
    Th11Data_WriteArchive(directory, &m_Version, 1);
    Th11Data_WriteFile(
        directory, route->msg_paths[CHARACTER_REIMU][0], m_Bytes, size);
    CHECK(Result_Log(Th11Data_Mount(directory), LOG_LEVEL_ERROR));
    const RESULT result = GuiMsg_Load(STAGE_1, CHARACTER_REIMU, 0, file);
    Th11Data_Unmount();
    Mem_Free(directory);
    return result;
}

static void M_Reject(const size_t size)
{
    GUI_MSG_FILE file;
    CHECK(!Result_Ignore(M_Load(size, &file)));
    CHECK(file.scripts == nullptr);
    CHECK_EQ_INT(file.count, 0);
    GuiMsg_Free(&file);
}

TEST(header_flags_text_and_unknown_opcodes_survive_parsing)
{
    TH11_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    const uint8_t unknown[] = { 1, 2, 3 };
    MsgBuilder_Instr(&b, 1, 200, unknown, sizeof(unknown));
    MsgBuilder_Text(&b, GUI_MSG_OP_TEXT, "地霊殿");
    MsgBuilder_Instr(&b, 100, GUI_MSG_OP_END, nullptr, 0);
    M_Finish(&b);
    M_U32(8, 0x12345678);
    GUI_MSG_FILE file;
    CHECK(Result_Log(M_Load(m_Size, &file), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(file.count, 1);
    CHECK_EQ_INT(file.scripts[0].flags, 0x12345678);
    CHECK_EQ_INT(file.scripts[0].count, 3);
    CHECK_EQ_INT(file.scripts[0].instrs[0].opcode, 200);
    CHECK_EQ_INT(file.scripts[0].instrs[2].time, 100);
    CHECK(strcmp(file.scripts[0].instrs[1].text, "地霊殿") == 0);
    GuiMsg_Free(&file);
    CHECK(file.scripts == nullptr && file.count == 0);
    GuiMsg_Free(&file);
}

TEST(lines_lose_their_translator_note_marks)
{
    TH11_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    MsgBuilder_Text(&b, GUI_MSG_OP_TEXT, "\x15It's hard to see");
    MsgBuilder_Text(&b, GUI_MSG_OP_TEXT, "Autumn\x14Note");
    MsgBuilder_Instr(&b, 100, GUI_MSG_OP_END, nullptr, 0);
    M_Finish(&b);
    GUI_MSG_FILE file;
    CHECK(Result_Log(M_Load(m_Size, &file), LOG_LEVEL_ERROR));
    CHECK_EQ_STR(file.scripts[0].instrs[0].text, "It's hard to see");
    CHECK_EQ_STR(file.scripts[0].instrs[1].text, "Autumn");
    GuiMsg_Free(&file);
}

TEST(cutting_the_note_marks_keeps_the_markup_between_them)
{
    char text[] = "\x15<t$Reimu >Morning\x14Note";
    GuiMsg_CutNoteMarks(text);
    CHECK_EQ_STR(text, "<t$Reimu >Morning");
}

TEST(a_translation_replaces_the_lines_of_its_box)
{
    TRANSLATION *const translation = TestStrings_ReadFile(
        "msg/st01_00a.toml",
        "[lines]\n"
        "\"0.0.0.0\" = \"Why did I come down here?\"\n"
        "\"0.0.0.1\" = \"It's soaking wet.\"\n");
    Translator_Init(translation);
    TH11_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    MsgBuilder_Text(&b, GUI_MSG_OP_TEXT, "地霊殿");
    MsgBuilder_Instr(&b, 100, GUI_MSG_OP_END, nullptr, 0);
    M_Finish(&b);
    GUI_MSG_FILE file;
    CHECK(Result_Log(M_Load(m_Size, &file), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(file.scripts[0].count, 3);
    CHECK_EQ_STR(file.scripts[0].instrs[0].text, "Why did I come down here?");
    CHECK_EQ_STR(file.scripts[0].instrs[1].text, "It's soaking wet.");
    GuiMsg_Free(&file);
    Translator_Free();
    Translation_Free(translation);
}

TEST(a_translated_script_loses_its_text_offsets)
{
    TRANSLATION *const translation = TestStrings_ReadFile(
        "msg/st01_00a.toml", "[lines]\n\"0.0.0.0\" = \"Why?\"\n");
    Translator_Init(translation);
    TH11_MSG_BUILDER b;
    MsgBuilder_Init(&b, 2);
    MsgBuilder_Value(&b, 0, GUI_MSG_OP_TEXT_OFFSET, 8);
    MsgBuilder_Text(&b, GUI_MSG_OP_TEXT, "地霊殿");
    MsgBuilder_Instr(&b, 100, GUI_MSG_OP_END, nullptr, 0);
    MsgBuilder_NextScript(&b);
    MsgBuilder_Value(&b, 0, GUI_MSG_OP_TEXT_OFFSET, 8);
    MsgBuilder_Instr(&b, 100, GUI_MSG_OP_END, nullptr, 0);
    M_Finish(&b);
    GUI_MSG_FILE file;
    CHECK(Result_Log(M_Load(m_Size, &file), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(file.scripts[0].count, 2);
    CHECK_EQ_INT(file.scripts[0].instrs[0].opcode, GUI_MSG_OP_TEXT);
    CHECK_EQ_STR(file.scripts[0].instrs[0].text, "Why?");
    CHECK_EQ_INT(file.scripts[1].count, 2);
    CHECK_EQ_INT(file.scripts[1].instrs[0].opcode, GUI_MSG_OP_TEXT_OFFSET);
    GuiMsg_Free(&file);
    Translator_Free();
    Translation_Free(translation);
}

TEST(all_known_argument_types_keep_signed_values)
{
    TH11_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    const uint8_t signed_byte[] = { 0xff };
    const uint8_t size = sizeof(signed_byte);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_SKIPPABLE, signed_byte, size);
    MsgBuilder_Value(&b, 0, GUI_MSG_OP_WAIT, -123);
    MsgBuilder_Value(&b, 0, GUI_MSG_OP_PLAYER_FACE, -123);
    MsgBuilder_Value(&b, 0, GUI_MSG_OP_BOSS_FACE, -123);
    MsgBuilder_Value(&b, 0, GUI_MSG_OP_TEXT_OFFSET, -123);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_END, nullptr, 0);
    M_Finish(&b);
    GUI_MSG_FILE file;
    CHECK(Result_Ignore(M_Load(m_Size, &file)));
    CHECK_EQ_INT(file.scripts[0].instrs[0].value, -1);
    for (int32_t i = 1; i < 5; i++) {
        CHECK_EQ_INT(file.scripts[0].instrs[i].value, -123);
    }
    GuiMsg_Free(&file);
}

TEST(shared_offsets_are_separate_owned_scripts)
{
    TH11_MSG_BUILDER b;
    MsgBuilder_Init(&b, 2);
    MsgBuilder_Text(&b, GUI_MSG_OP_TEXT, "shared");
    MsgBuilder_Instr(&b, 100, GUI_MSG_OP_END, nullptr, 0);
    M_Finish(&b);
    // Points the second script at the first, with flags of its own.
    M_U32(12, 20);
    M_U32(16, 9);
    GUI_MSG_FILE file;
    CHECK(Result_Ignore(M_Load(m_Size, &file)));
    CHECK_EQ_INT(file.count, 2);
    CHECK(file.scripts[0].instrs != file.scripts[1].instrs);
    CHECK(file.scripts[0].instrs[0].text != file.scripts[1].instrs[0].text);
    CHECK(strcmp(file.scripts[1].instrs[0].text, "shared") == 0);
    GuiMsg_Free(&file);
}

TEST(truncated_headers_tables_and_instruction_headers_fail_empty)
{
    TH11_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_END, nullptr, 0);
    M_Finish(&b);
    for (size_t size = 0; size < m_Size; size++) {
        M_Reject(size);
    }
    M_U32(0, 0xffffffffu);
    M_Reject(m_Size);
    M_U32(0, 0x7fffffffu);
    M_Reject(m_Size);
}

TEST(script_offsets_must_point_into_the_instruction_area)
{
    TH11_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_END, nullptr, 0);
    M_Finish(&b);
    const uint32_t offsets[] = { 0, 4, 8, 11, 16, 0xffffffffu };
    for (size_t i = 0; i < sizeof(offsets) / sizeof(offsets[0]); i++) {
        M_U32(4, offsets[i]);
        M_Reject(m_Size);
    }
}

TEST(missing_end_and_short_known_arguments_fail_empty)
{
    TH11_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    MsgBuilder_Instr(&b, 0, 200, nullptr, 0);
    M_Finish(&b);
    M_Reject(m_Size);
    const uint8_t short_arg[3] = { 1, 2, 3 };
    const uint8_t opcodes[] = {
        GUI_MSG_OP_WAIT,
        GUI_MSG_OP_PLAYER_FACE,
        GUI_MSG_OP_BOSS_FACE,
        GUI_MSG_OP_TEXT_OFFSET,
    };
    for (size_t i = 0; i < sizeof(opcodes); i++) {
        MsgBuilder_Init(&b, 1);
        MsgBuilder_Instr(&b, 0, opcodes[i], short_arg, sizeof(short_arg));
        MsgBuilder_Instr(&b, 0, GUI_MSG_OP_END, nullptr, 0);
        M_Finish(&b);
        M_Reject(m_Size);
    }
    MsgBuilder_Init(&b, 1);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_SKIPPABLE, nullptr, 0);
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_END, nullptr, 0);
    M_Finish(&b);
    M_Reject(m_Size);
}

TEST(text_requires_a_terminator_and_valid_cp932)
{
    TH11_MSG_BUILDER b;
    MsgBuilder_Init(&b, 1);
    const uint8_t no_end[] = { 'A' ^ 0x77 };
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_TEXT, no_end, sizeof(no_end));
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_END, nullptr, 0);
    M_Finish(&b);
    M_Reject(m_Size);
    MsgBuilder_Init(&b, 1);
    const uint8_t invalid[] = { 0x81 ^ 0x77, 0 ^ 0x7e };
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_FIRST_LINE, invalid, sizeof(invalid));
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_END, nullptr, 0);
    M_Finish(&b);
    M_Reject(m_Size);
}

TEST(partial_second_script_failure_releases_previously_decoded_text)
{
    TH11_MSG_BUILDER b;
    MsgBuilder_Init(&b, 2);
    MsgBuilder_Text(&b, GUI_MSG_OP_TEXT, "first script");
    MsgBuilder_Instr(&b, 0, GUI_MSG_OP_END, nullptr, 0);
    M_Finish(&b);
    M_U32(12, 0xffffffffu);
    M_Reject(m_Size);
}

static int32_t M_GetDialogueIndex(const char *const name)
{
    int32_t index = 0;
    for (int32_t stage = STAGE_1; stage <= STAGE_EXTRA; stage++) {
        const SESSION_STAGE_ROUTE *const route = Session_GetStageRoute(stage);
        for (int32_t character = 0; character < CHARACTER_COUNT; character++) {
            for (int32_t partner = 0; partner < PARTNER_COUNT; partner++) {
                if (strcmp(name, route->msg_paths[character][partner]) == 0) {
                    return index;
                }
                index++;
            }
        }
    }
    return -1;
}

static int32_t M_GetEndingIndex(const char *const name)
{
    for (int32_t i = 0; i < M_ENDING_FILE_COUNT; i++) {
        if (strcmp(name, m_EndingFiles[i]) == 0) {
            return i;
        }
    }
    return -1;
}

TEST(every_retail_dialogue_loads_and_all_other_msg_names_are_known_endings)
{
    READER reader;
    CHECK(Result_Log(Th11Data_OpenRetailArchive(&reader), LOG_LEVEL_ERROR));
    ARCHIVE *archive = nullptr;
    CHECK(Result_Log(
        Archive_Open(&g_DataFormat, &reader, &g_HeapAllocator, &archive),
        LOG_LEVEL_ERROR));
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    bool dialogue_seen[M_DIALOGUE_FILE_COUNT] = {};
    bool ending_seen[M_ENDING_FILE_COUNT] = {};
    int32_t files = 0;
    int32_t endings = 0;
    int32_t scripts = 0;
    int32_t instructions = 0;
    int32_t texts = 0;
    for (int32_t i = 0; i < Archive_GetCount(archive); i++) {
        const ARCHIVE_ENTRY *const entry = Archive_GetEntry(archive, i);
        const char *const name = ArchiveEntry_GetName(entry);
        const size_t length = strlen(name);
        if (length < 4 || strcmp(name + length - 4, ".msg") != 0) {
            continue;
        }
        const int32_t route = M_GetDialogueIndex(name);
        if (route < 0) {
            const int32_t ending = M_GetEndingIndex(name);
            if (ending < 0) {
                TEST_FAIL("unclassified native MSG file: %s", name);
            } else {
                CHECK(!ending_seen[ending]);
                ending_seen[ending] = true;
                endings++;
                printf("  separate ending-format MSG: %s\n", name);
            }
            continue;
        }
        CHECK(!dialogue_seen[route]);
        const int32_t stage =
            STAGE_1 + route / (CHARACTER_COUNT * PARTNER_COUNT);
        const int32_t character = (route / PARTNER_COUNT) % CHARACTER_COUNT;
        const int32_t partner = route % PARTNER_COUNT;
        GUI_MSG_FILE file;
        if (!Result_Log(
                GuiMsg_Load(stage, character, partner, &file),
                LOG_LEVEL_ERROR)) {
            TEST_FAIL("cannot parse stage dialogue: %s", name);
        } else {
            dialogue_seen[route] = true;
            files++;
            scripts += file.count;
            for (int32_t j = 0; j < file.count; j++) {
                instructions += file.scripts[j].count;
                CHECK(file.scripts[j].count > 0);
                CHECK_EQ_INT(
                    file.scripts[j].instrs[file.scripts[j].count - 1].opcode,
                    GUI_MSG_OP_END);
                for (int32_t k = 0; k < file.scripts[j].count; k++) {
                    if (file.scripts[j].instrs[k].text != nullptr) {
                        texts++;
                    }
                }
            }
        }
        GuiMsg_Free(&file);
    }
    for (int32_t i = 0; i < M_DIALOGUE_FILE_COUNT; i++) {
        CHECK(dialogue_seen[i]);
    }
    for (int32_t i = 0; i < M_ENDING_FILE_COUNT; i++) {
        CHECK(ending_seen[i]);
    }
    CHECK_EQ_INT(files, M_DIALOGUE_FILE_COUNT);
    CHECK_EQ_INT(endings, M_ENDING_FILE_COUNT);
    CHECK(scripts > 0 && instructions > scripts && texts > 0);
    printf(
        "  retail dialogue: %d files, %d scripts, %d instructions, %d texts; "
        "%d separate ending/staff files\n",
        files, scripts, instructions, texts, endings);
    Archive_Close(archive);
    Th11Data_Unmount();
}
