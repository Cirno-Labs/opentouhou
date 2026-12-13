#include "tests/msg_builder.h"
#include "tests/msg_check.h"
#include "tests/test.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/io/reader.h"
#include "stg/msg.h"

#define M_KOUMA "\xe7\xb4\x85\xe9\xad\x94" // 紅魔 in UTF-8
#define M_SONG_COUNT 4

static const MSG_LIMITS m_Limits = {
    .last_op = MSG_OP_FADE_OUT_SCREEN,
    .song_count = M_SONG_COUNT,
    .side_count = MSG_SIDE_COUNT,
    .interrupt_count = MSG_SIDE_COUNT + MSG_LINE_COUNT,
};

// The limits of a game like th08: four portraits, a song that stops the
// music and texts stored xor 0x77.
static const MSG_LIMITS m_Th08Limits = {
    .last_op = MSG_OP_START_CHOICE,
    .song_count = M_SONG_COUNT,
    .song_stops = true,
    .side_count = MSG_PORTRAIT_COUNT,
    .interrupt_count = MSG_PORTRAIT_COUNT + MSG_LINE_COUNT,
    .text_key = 0x77,
};

// Reads the bytes of msg into file under limits.
static RESULT M_ReadWith(
    const MSG_BUILDER *const msg, const MSG_LIMITS *const limits,
    MSG_FILE *const file)
{
    static uint8_t bytes[MSG_BUILDER_MAX_SIZE];
    const size_t size = MsgBuilder_Build(msg, bytes);
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    return Msg_Load(&reader, limits, file);
}

// Reads the bytes of msg into file.
static RESULT M_Read(const MSG_BUILDER *const msg, MSG_FILE *const file)
{
    return M_ReadWith(msg, &m_Limits, file);
}

// Checks that msg fails to read and leaves the file empty.
static void M_CheckRejected(const MSG_BUILDER *const msg)
{
    MSG_FILE file = { .count = 7 };
    CHECK(!Result_Ignore(M_Read(msg, &file)));
    CHECK_EQ_INT(file.count, 0);
    CHECK(file.scripts == nullptr);
}

TEST(a_good_file_reads_every_instruction)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_OpWho(&msg, s, 0, MSG_OP_PORTRAIT_SCRIPT, 1, 3);
    MsgBuilder_OpWho(&msg, s, 1, MSG_OP_PORTRAIT_SPRITE, 0, 2);
    MsgBuilder_OpText(&msg, s, 2, MSG_OP_LINE, 1, 1, M_KOUMA);
    MsgBuilder_OpInt(&msg, s, 3, MSG_OP_WAIT, 90);
    MsgBuilder_OpWho(&msg, s, 4, MSG_OP_INTERRUPT, 3, 0x102);
    MsgBuilder_Op(&msg, s, 5, MSG_OP_RELEASE_TIMELINE);
    MsgBuilder_OpInt(&msg, s, 6, MSG_OP_SONG, 3);
    MsgBuilder_OpText(&msg, s, 7, MSG_OP_NAMEPLATE, 0, 0, "Reimu");
    MsgBuilder_Op(&msg, s, 8, MSG_OP_STAGE_CLEAR);
    MsgBuilder_Op(&msg, s, 9, MSG_OP_FADE_OUT_MUSIC);
    MsgBuilder_OpByte(&msg, s, 10, MSG_OP_SKIPPABLE, 1);
    MsgBuilder_Op(&msg, s, 11, MSG_OP_FADE_OUT_SCREEN);
    MsgBuilder_Op(&msg, s, 12, MSG_OP_HALT);
    // Past the halt, nothing is read.
    MsgBuilder_Op(&msg, s, 13, 0xff);
    const int32_t t = MsgBuilder_BeginScript(&msg);
    MsgBuilder_Op(&msg, t, 0, MSG_OP_NEXT_SCENE);
    const int32_t u = MsgBuilder_BeginScript(&msg);
    MsgBuilder_Op(&msg, u, 0, MSG_OP_END);
    MSG_FILE file;
    CHECK(Result_Log(M_Read(&msg, &file), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(file.count, 3);
    CHECK_EQ_INT(file.scripts[0].count, 13);
    CHECK_EQ_INT(file.scripts[1].count, 1);
    CHECK_EQ_INT(file.scripts[2].count, 1);
    const MSG_INSTR *const in = file.scripts[0].instrs;
    for (int32_t i = 0; i < 13; i++) {
        CHECK_EQ_INT(in[i].time, i);
    }
    CHECK_EQ_INT(in[0].opcode, MSG_OP_PORTRAIT_SCRIPT);
    CHECK_EQ_INT(in[0].who, 1);
    CHECK_EQ_INT(in[0].index, 3);
    CHECK_EQ_INT(in[1].who, 0);
    CHECK_EQ_INT(in[1].index, 2);
    CHECK_EQ_INT(in[2].who, 1);
    CHECK_EQ_INT(in[2].index, 1);
    CHECK_EQ_STR(in[2].text, M_KOUMA);
    CHECK_EQ_INT(in[3].value, 90);
    CHECK_EQ_INT(in[4].who, 3);
    CHECK_EQ_INT(in[4].index, 2); // the low byte only
    CHECK_EQ_INT(in[6].value, 3);
    CHECK_EQ_STR(in[7].text, "Reimu");
    CHECK_EQ_INT(in[10].value, 1);
    CHECK_EQ_INT(in[11].opcode, MSG_OP_FADE_OUT_SCREEN);
    CHECK_EQ_INT(in[12].opcode, MSG_OP_HALT);
    CHECK_EQ_INT(file.scripts[1].instrs[0].opcode, MSG_OP_NEXT_SCENE);
    Msg_Free(&file);
    CHECK_EQ_INT(file.count, 0);
}

TEST(a_short_header_fails_the_read)
{
    MSG_FILE file = { .count = 7 };
    static const uint8_t bytes[2] = { 1, 0 };
    READER reader;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    CHECK(!Result_Ignore(Msg_Load(&reader, &m_Limits, &file)));
    CHECK_EQ_INT(file.count, 0);
    // A count of offsets that the file cannot hold fails too.
    static const uint8_t many[8] = { 9, 0, 0, 0, 8, 0, 0, 0 };
    Reader_OpenBuffer(&reader, many, sizeof(many), nullptr);
    CHECK(!Result_Ignore(Msg_Load(&reader, &m_Limits, &file)));
    CHECK(file.scripts == nullptr);
}

TEST(a_bad_offset_fails_the_read)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    MsgBuilder_Op(&msg, MsgBuilder_BeginScript(&msg), 0, MSG_OP_END);
    MsgBuilder_SetOffset(&msg, 0, -4);
    M_CheckRejected(&msg);
    MsgBuilder_SetOffset(&msg, 0, 0x1000);
    M_CheckRejected(&msg);
}

TEST(a_script_without_an_end_fails_the_read)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_RELEASE_TIMELINE);
    M_CheckRejected(&msg);
    // A second script that is good does not keep the first one.
    MsgBuilder_Init(&msg);
    MsgBuilder_Op(&msg, MsgBuilder_BeginScript(&msg), 0, MSG_OP_END);
    MsgBuilder_Op(
        &msg, MsgBuilder_BeginScript(&msg), 0, MSG_OP_RELEASE_TIMELINE);
    M_CheckRejected(&msg);
}

TEST(short_arguments_fail_the_read)
{
    static const struct {
        uint8_t opcode;
        uint8_t size;
    } cases[] = {
        { MSG_OP_PORTRAIT_SCRIPT, 3 },
        { MSG_OP_PORTRAIT_SPRITE, 3 },
        { MSG_OP_LINE, 4 },
        { MSG_OP_WAIT, 3 },
        { MSG_OP_INTERRUPT, 2 },
        { MSG_OP_SONG, 3 },
        { MSG_OP_NAMEPLATE, 4 },
        { MSG_OP_SKIPPABLE, 0 },
    };
    static const uint8_t zeros[8] = {};
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        MSG_BUILDER msg;
        MsgBuilder_Init(&msg);
        const int32_t s = MsgBuilder_BeginScript(&msg);
        MsgBuilder_Instr(&msg, s, 0, cases[i].opcode, zeros, cases[i].size);
        MsgBuilder_Op(&msg, s, 0, MSG_OP_END);
        M_CheckRejected(&msg);
        // One more byte reads.
        MsgBuilder_Init(&msg);
        const int32_t t = MsgBuilder_BeginScript(&msg);
        MsgBuilder_Instr(
            &msg, t, 0, cases[i].opcode, zeros, (uint8_t)(cases[i].size + 1));
        MsgBuilder_Op(&msg, t, 0, MSG_OP_END);
        MSG_FILE file;
        CHECK(Result_Log(M_Read(&msg, &file), LOG_LEVEL_ERROR));
        Msg_Free(&file);
    }
}

TEST(an_unknown_opcode_fails_the_read)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_FADE_OUT_SCREEN + 1);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_END);
    M_CheckRejected(&msg);
}

TEST(a_bad_text_fails_the_read)
{
    // Without its NUL, and with a lead byte that no trail byte follows.
    static const uint8_t no_end[] = { 0, 0, 0, 0, 'a', 'b' };
    static const uint8_t bad[] = { 0, 0, 0, 0, 0x81, 0x20, 0 };
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_Instr(&msg, s, 0, MSG_OP_LINE, no_end, sizeof(no_end));
    MsgBuilder_Op(&msg, s, 0, MSG_OP_END);
    M_CheckRejected(&msg);
    MsgBuilder_Init(&msg);
    s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_Instr(&msg, s, 0, MSG_OP_NAMEPLATE, bad, sizeof(bad));
    MsgBuilder_Op(&msg, s, 0, MSG_OP_END);
    M_CheckRejected(&msg);
}

// A UTF-8 replacement file loads, as Cp932_DecodeText reads valid UTF-8
// bytes as themselves instead of as CP932.
TEST(a_utf8_text_reads_as_itself)
{
    static const uint8_t utf8[] = { 0, 0, 0, 0, 0xe7, 0xb4, 0x85, 0 };
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_Instr(&msg, s, 0, MSG_OP_LINE, utf8, sizeof(utf8));
    MsgBuilder_Op(&msg, s, 0, MSG_OP_END);
    MSG_FILE file = {};
    CHECK(IS_OK(M_Read(&msg, &file)));
    CHECK_EQ_STR(file.scripts[0].instrs[0].text, "\xe7\xb4\x85");
    Msg_Free(&file);
}

TEST(names_out_of_range_fail_the_read)
{
    static const struct {
        uint8_t opcode;
        int16_t who;
        int16_t index;
        bool good;
    } cases[] = {
        { MSG_OP_PORTRAIT_SCRIPT, 2, 0, false },
        { MSG_OP_PORTRAIT_SPRITE, -1, 0, false },
        { MSG_OP_PORTRAIT_SPRITE, 1, 9, true },
        { MSG_OP_LINE, 2, 0, false },
        { MSG_OP_LINE, 0, 2, false },
        { MSG_OP_NAMEPLATE, 1, -1, false },
        { MSG_OP_NAMEPLATE, 1, 1, true },
        { MSG_OP_INTERRUPT, 4, 1, false },
        { MSG_OP_INTERRUPT, 3, 1, true },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        MSG_BUILDER msg;
        MsgBuilder_Init(&msg);
        const int32_t s = MsgBuilder_BeginScript(&msg);
        if (cases[i].opcode == MSG_OP_LINE
            || cases[i].opcode == MSG_OP_NAMEPLATE) {
            MsgBuilder_OpText(
                &msg, s, 0, cases[i].opcode, cases[i].who, cases[i].index, "a");
        } else {
            MsgBuilder_OpWho(
                &msg, s, 0, cases[i].opcode, cases[i].who, cases[i].index);
        }
        MsgBuilder_Op(&msg, s, 0, MSG_OP_END);
        if (cases[i].good) {
            MSG_FILE file;
            CHECK(Result_Log(M_Read(&msg, &file), LOG_LEVEL_ERROR));
            Msg_Free(&file);
        } else {
            M_CheckRejected(&msg);
        }
    }
}

TEST(a_song_out_of_range_fails_the_read)
{
    static const int32_t songs[] = { -1, M_SONG_COUNT };
    for (size_t i = 0; i < 2; i++) {
        MSG_BUILDER msg;
        MsgBuilder_Init(&msg);
        const int32_t s = MsgBuilder_BeginScript(&msg);
        MsgBuilder_OpInt(&msg, s, 0, MSG_OP_SONG, songs[i]);
        MsgBuilder_Op(&msg, s, 0, MSG_OP_END);
        M_CheckRejected(&msg);
    }
}

TEST(an_opcode_past_the_last_one_fails_the_read)
{
    static const MSG_LIMITS limits = {
        .last_op = MSG_OP_SKIPPABLE,
        .song_count = M_SONG_COUNT,
    };
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_FADE_OUT_SCREEN);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_END);
    static uint8_t bytes[MSG_BUILDER_MAX_SIZE];
    const size_t size = MsgBuilder_Build(&msg, bytes);
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    MSG_FILE file = { .count = 7 };
    CHECK(!Result_Ignore(Msg_Load(&reader, &limits, &file)));
    CHECK_EQ_INT(file.count, 0);
}

TEST(a_text_key_decodes_the_texts)
{
    static const char plain[] = "Hi";
    uint8_t stored[sizeof(plain)];
    for (size_t i = 0; i < sizeof(plain); i++) {
        stored[i] = (uint8_t)plain[i] ^ m_Th08Limits.text_key;
    }
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_Instr(&msg, s, 0, MSG_OP_TEXT, stored, sizeof(stored));
    MsgBuilder_Op(&msg, s, 0, MSG_OP_END);
    MSG_FILE file;
    CHECK(Result_Log(M_ReadWith(&msg, &m_Th08Limits, &file), LOG_LEVEL_ERROR));
    CHECK_EQ_STR(file.scripts[0].instrs[0].text, plain);
    Msg_Free(&file);
}

TEST(a_song_of_minus_one_stops_the_music_where_the_limits_allow)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_OpInt(&msg, s, 0, MSG_OP_SONG, -1);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_END);
    MSG_FILE file;
    CHECK(Result_Log(M_ReadWith(&msg, &m_Th08Limits, &file), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(file.scripts[0].instrs[0].value, -1);
    Msg_Free(&file);
    M_CheckRejected(&msg);
}

TEST(the_side_count_of_the_limits_bounds_the_portraits)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_OpWho(&msg, s, 0, MSG_OP_PORTRAIT_SCRIPT, 3, 0);
    MsgBuilder_OpWho(&msg, s, 0, MSG_OP_INTERRUPT, 5, 0);
    MsgBuilder_Op(&msg, s, 0, MSG_OP_END);
    MSG_FILE file;
    CHECK(Result_Log(M_ReadWith(&msg, &m_Th08Limits, &file), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(file.scripts[0].instrs[0].who, 3);
    CHECK_EQ_INT(file.scripts[0].instrs[1].who, 5);
    Msg_Free(&file);
    M_CheckRejected(&msg);
    MsgBuilder_Init(&msg);
    const int32_t t = MsgBuilder_BeginScript(&msg);
    MsgBuilder_OpWho(&msg, t, 0, MSG_OP_PORTRAIT_SCRIPT, 4, 0);
    MsgBuilder_Op(&msg, t, 0, MSG_OP_END);
    MSG_FILE rejected = { .count = 7 };
    CHECK(!Result_Ignore(M_ReadWith(&msg, &m_Th08Limits, &rejected)));
    CHECK_EQ_INT(rejected.count, 0);
}

TEST(a_written_file_reads_back_as_the_same_instructions)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_OpWho(&msg, s, 0, MSG_OP_PORTRAIT_SCRIPT, 1, 3);
    MsgBuilder_OpText(&msg, s, 2, MSG_OP_LINE, 1, 1, M_KOUMA);
    MsgBuilder_OpInt(&msg, s, 3, MSG_OP_WAIT, 90);
    MsgBuilder_OpWho(&msg, s, 4, MSG_OP_INTERRUPT, 3, 2);
    MsgBuilder_OpInt(&msg, s, 6, MSG_OP_SONG, 3);
    MsgBuilder_OpText(&msg, s, 7, MSG_OP_NAMEPLATE, 0, 0, "Reimu");
    MsgBuilder_OpByte(&msg, s, 10, MSG_OP_SKIPPABLE, 1);
    MsgBuilder_Op(&msg, s, 12, MSG_OP_HALT);
    const int32_t t = MsgBuilder_BeginScript(&msg);
    MsgBuilder_Op(&msg, t, 0, MSG_OP_NEXT_SCENE);
    MSG_FILE file;
    CHECK(Result_Log(M_Read(&msg, &file), LOG_LEVEL_ERROR));
    MSG_FILE reread;
    MsgCheck_Reread(&file, &m_Limits, &reread);
    MsgCheck_Same(&file, &reread);
    Msg_Free(&reread);
    Msg_Free(&file);
}

TEST(a_written_file_keeps_the_text_key_and_the_hidden_note)
{
    MSG_BUILDER msg;
    MsgBuilder_Init(&msg);
    const int32_t s = MsgBuilder_BeginScript(&msg);
    MsgBuilder_OpText(&msg, s, 0, MSG_OP_LINE, 0, 0, "x");
    MsgBuilder_OpText(&msg, s, 1, MSG_OP_LINE, 0, 1, "y");
    MsgBuilder_Op(&msg, s, 2, MSG_OP_END);
    MSG_FILE file;
    CHECK(Result_Log(M_Read(&msg, &file), LOG_LEVEL_ERROR));
    Mem_Free(file.scripts[0].instrs[0].text);
    file.scripts[0].instrs[0].text = Str_Dup("Hello " M_KOUMA);
    file.scripts[0].instrs[1].removes_note = true;
    MSG_FILE reread;
    MsgCheck_Reread(&file, &m_Th08Limits, &reread);
    MsgCheck_Same(&file, &reread);
    Msg_Free(&reread);
    Msg_Free(&file);
}
