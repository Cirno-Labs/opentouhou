#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_data.h"
#include "th11/data.h"
#include "th11/gui/msg.h"
#include "th11/session.h"

#include "core/archive.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"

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

static void M_Begin(void)
{
    memset(m_Bytes, 0, sizeof(m_Bytes));
    M_U32(0, 1);
    M_U32(4, 12);
    M_U32(8, 0x12345678);
    m_Size = 12;
}

static void M_Instr(
    const uint16_t time, const uint8_t opcode, const uint8_t *const payload,
    const uint8_t size)
{
    m_Bytes[m_Size++] = (uint8_t)time;
    m_Bytes[m_Size++] = (uint8_t)(time >> 8);
    m_Bytes[m_Size++] = opcode;
    m_Bytes[m_Size++] = size;
    if (size != 0) {
        memcpy(m_Bytes + m_Size, payload, size);
    }
    m_Size += size;
}

static void M_Text(const char *const text)
{
    char *bytes = nullptr;
    CHECK(Result_Ignore(Cp932_Encode(text, strlen(text), &bytes)));
    const size_t size = strlen(bytes) + 1;
    uint8_t payload[255];
    uint8_t key = 0x77;
    uint8_t step = 7;
    for (size_t i = 0; i < size; i++) {
        payload[i] = (uint8_t)bytes[i] ^ key;
        key = (uint8_t)(key + step);
        step = (uint8_t)(step + 0x10);
    }
    Mem_Free(bytes);
    M_Instr(42, GUI_MSG_OP_TEXT, payload, (uint8_t)size);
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
    M_Begin();
    const uint8_t unknown[] = { 1, 2, 3 };
    M_Instr(1, 200, unknown, sizeof(unknown));
    M_Text("地霊殿");
    M_Instr(100, GUI_MSG_OP_END, nullptr, 0);
    GUI_MSG_FILE file;
    CHECK(Result_Log(M_Load(m_Size, &file), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(file.count, 1);
    CHECK_EQ_INT(file.scripts[0].flags, 0x12345678);
    CHECK_EQ_INT(file.scripts[0].count, 3);
    CHECK_EQ_INT(file.scripts[0].instrs[0].opcode, 200);
    CHECK_EQ_INT(file.scripts[0].instrs[1].time, 42);
    CHECK(strcmp(file.scripts[0].instrs[1].text, "地霊殿") == 0);
    GuiMsg_Free(&file);
    CHECK(file.scripts == nullptr && file.count == 0);
    GuiMsg_Free(&file);
}

TEST(all_known_argument_types_keep_signed_values)
{
    M_Begin();
    const uint8_t negative[] = { 0x85, 0xff, 0xff, 0xff };
    const uint8_t signed_byte[] = { 0xff };
    M_Instr(0, GUI_MSG_OP_SKIPPABLE, signed_byte, sizeof(signed_byte));
    M_Instr(0, GUI_MSG_OP_WAIT, negative, sizeof(negative));
    M_Instr(0, GUI_MSG_OP_PLAYER_FACE, negative, sizeof(negative));
    M_Instr(0, GUI_MSG_OP_BOSS_FACE, negative, sizeof(negative));
    M_Instr(0, GUI_MSG_OP_TEXT_OFFSET, negative, sizeof(negative));
    M_Instr(0, GUI_MSG_OP_END, nullptr, 0);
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
    M_Begin();
    M_U32(0, 2);
    M_U32(4, 20);
    M_U32(12, 20);
    M_U32(16, 9);
    m_Size = 20;
    M_Text("shared");
    M_Instr(100, GUI_MSG_OP_END, nullptr, 0);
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
    M_Begin();
    M_Instr(0, GUI_MSG_OP_END, nullptr, 0);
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
    M_Begin();
    M_Instr(0, GUI_MSG_OP_END, nullptr, 0);
    const uint32_t offsets[] = { 0, 4, 8, 11, 16, 0xffffffffu };
    for (size_t i = 0; i < sizeof(offsets) / sizeof(offsets[0]); i++) {
        M_U32(4, offsets[i]);
        M_Reject(m_Size);
    }
}

TEST(missing_end_and_short_known_arguments_fail_empty)
{
    M_Begin();
    M_Instr(0, 200, nullptr, 0);
    M_Reject(m_Size);
    const uint8_t short_arg[3] = { 1, 2, 3 };
    const uint8_t opcodes[] = {
        GUI_MSG_OP_WAIT,
        GUI_MSG_OP_PLAYER_FACE,
        GUI_MSG_OP_BOSS_FACE,
        GUI_MSG_OP_TEXT_OFFSET,
    };
    for (size_t i = 0; i < sizeof(opcodes); i++) {
        M_Begin();
        M_Instr(0, opcodes[i], short_arg, sizeof(short_arg));
        M_Instr(0, GUI_MSG_OP_END, nullptr, 0);
        M_Reject(m_Size);
    }
    M_Begin();
    M_Instr(0, GUI_MSG_OP_SKIPPABLE, nullptr, 0);
    M_Instr(0, GUI_MSG_OP_END, nullptr, 0);
    M_Reject(m_Size);
}

TEST(text_requires_a_terminator_and_valid_cp932)
{
    M_Begin();
    const uint8_t no_end[] = { 'A' ^ 0x77 };
    M_Instr(0, GUI_MSG_OP_TEXT, no_end, sizeof(no_end));
    M_Instr(0, GUI_MSG_OP_END, nullptr, 0);
    M_Reject(m_Size);
    M_Begin();
    const uint8_t invalid[] = { 0x81 ^ 0x77, 0 ^ 0x7e };
    M_Instr(0, GUI_MSG_OP_FIRST_LINE, invalid, sizeof(invalid));
    M_Instr(0, GUI_MSG_OP_END, nullptr, 0);
    M_Reject(m_Size);
}

TEST(partial_second_script_failure_releases_previously_decoded_text)
{
    M_Begin();
    M_U32(0, 2);
    M_U32(4, 20);
    M_U32(12, 0xffffffffu);
    m_Size = 20;
    M_Text("first script");
    M_Instr(0, GUI_MSG_OP_END, nullptr, 0);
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
