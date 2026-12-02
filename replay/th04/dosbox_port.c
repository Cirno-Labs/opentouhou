#include "replay/dosbox/dosbox.h"
#include "replay/th04/harness.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "core/hash/sha256.h"
#include "pc98/vsync.h"

#include <string.h>

#define M_MAIN 0xb377
#define M_INPUT_SEGMENT 0x0da1
#define M_INPUT_RESET 0x07cc
#define M_DELAY 0x002b
#define M_RESULT_OFFSET 0x0102
#define M_FOCUS_OFFSET 0x0100

static VSYNC_CLOCK m_Clock;
static uint16_t m_Data;
static uint16_t m_CodeSegment;
static uint16_t m_CodeOffset;
static uint16_t m_InputOffset;
static bool m_Ready;

static const char *const m_Programs[] = { "OP.EXE" };

static const DOSBOX_SITE m_Sites[] = {
    { 0, DOSBOX_SITE_CALL, 0, M_MAIN, false, 0 },
    { 0, DOSBOX_SITE_VSYNC, M_INPUT_SEGMENT, M_DELAY + 15, false, 1 },
    { 0, DOSBOX_SITE_CALL, M_INPUT_SEGMENT, M_INPUT_RESET, false, 2 },
};

#define M_BUTTON(name, mask) M_##name = mask,
enum { TH04_BUTTONS(M_BUTTON) };
#undef M_BUTTON

static const DOSBOX_KEY m_Keys[] = {
    { M_up, 0x3a, 0 },          { M_down, 0x3d, 0 },
    { M_left, 0x3b, 0 },        { M_right, 0x3c, 0 },
    { M_up_left, 0x42, '7' },   { M_up_right, 0x44, '9' },
    { M_down_left, 0x4a, '1' }, { M_down_right, 0x4c, '3' },
    { M_shot, 0x29, 'z' },      { M_space, 0x34, ' ' },
    { M_bomb, 0x2a, 'x' },      { M_cancel, 0, 0x1b },
    { M_ok, 0x1c, '\r' },       { M_q, 0x10, 'q' },
};

static uint16_t M_ReadWord(const uint16_t segment, const uint16_t offset)
{
    uint8_t bytes[2];
    Dosbox_Read(segment, offset, bytes, sizeof(bytes));
    return (uint16_t)(bytes[0] | (uint16_t)bytes[1] << 8);
}

static void M_PutWord(
    uint8_t *const bytes, const size_t at, const uint16_t value)
{
    bytes[at] = (uint8_t)value;
    bytes[at + 1] = (uint8_t)(value >> 8);
}

static size_t M_Call(
    uint8_t *const bytes, const size_t at, const uint16_t segment,
    const uint16_t offset)
{
    bytes[at] = 0x9a;
    M_PutWord(bytes, at + 1, offset);
    M_PutWord(bytes, at + 3, segment);
    return at + 5;
}

static size_t M_Store(
    uint8_t *const bytes, const size_t at, const uint8_t instruction,
    const uint16_t offset)
{
    bytes[at] = 0x2e;
    bytes[at + 1] = instruction;
    M_PutWord(bytes, at + 2, offset);
    return at + 4;
}

static void M_Setup(void)
{
    const uint16_t load = Dosbox_LoadSegment();
    const DOSBOX_REGS regs = Dosbox_Regs();
    ASSERT((uint32_t)regs.cs * 16 + regs.ip == (uint32_t)load * 16 + M_MAIN);
    ASSERT(regs.ds == (uint16_t)(load + 0x0f34));
    ASSERT(regs.sp >= 64 && regs.ip <= UINT16_MAX - 0x0110);
    uint8_t delay[21];
    Dosbox_Read(
        (uint16_t)(load + M_INPUT_SEGMENT), M_DELAY, delay, sizeof(delay));
    char hash[SHA256_HEX_SIZE];
    Sha256_ComputeHex(delay, sizeof(delay), hash);
    ASSERT(
        strcmp(
            hash,
            "1683f148a8bda60e6dbbe69510b3d79544e84057d6b7721facfaed4820f134aa")
        == 0);
    ASSERT(delay[15] == 0x72 && delay[16] == 0xf8);
    uint8_t reset[8];
    Dosbox_Read(
        (uint16_t)(load + M_INPUT_SEGMENT), M_INPUT_RESET, reset,
        sizeof(reset));
    ASSERT(
        reset[0] == 0x33 && reset[1] == 0xc0 && reset[2] == 0xa3
        && reset[5] == 0xa3);
    m_InputOffset = (uint16_t)(reset[3] | (uint16_t)reset[4] << 8);
    m_Data = regs.ds;
    ASSERT(M_ReadWord(m_Data, m_InputOffset) == 0);
    uint8_t instruction;
    Dosbox_Read(load, 0x2552 + 0x6a - 1, &instruction, 1);
    ASSERT(instruction == 0xcb);
    Dosbox_Read(load, 0x204e + 0x2a - 1, &instruction, 1);
    ASSERT(instruction == 0xcb);
    Dosbox_Read((uint16_t)(load + M_INPUT_SEGMENT), 0x08d4, &instruction, 1);
    ASSERT(instruction == 0xcb);
    m_CodeSegment = regs.cs;
    m_CodeOffset = regs.ip;
    uint8_t code[0x110];
    memset(code, 0x90, sizeof(code));
    code[M_FOCUS_OFFSET] = 0;
    M_PutWord(code, M_RESULT_OFFSET, 0);
    size_t at = M_Call(code, 0, load, 0x2552);
    const size_t loop = at;
    code[at++] = 0x6a;
    code[at++] = 1;
    at = M_Call(code, at, (uint16_t)(load + M_INPUT_SEGMENT), M_DELAY);
    at = M_Call(code, at, (uint16_t)(load + M_INPUT_SEGMENT), M_INPUT_RESET);
    at = M_Store(code, at, 0xa2, (uint16_t)(regs.ip + M_FOCUS_OFFSET));
    at = M_Call(code, at, load, 0x204e);
    at = M_Store(code, at, 0xa3, (uint16_t)(regs.ip + M_RESULT_OFFSET));
    code[at++] = 0xeb;
    code[at] = (uint8_t)(loop - (at + 1));
    Dosbox_Write(regs.cs, regs.ip, code, sizeof(code));
    m_Ready = true;
}

static bool M_Idle(void *context)
{
    return false;
}

static void M_Seed(void *context)
{
    memset(&m_Clock, 0, sizeof(m_Clock));
}

static bool M_Advance(void *context)
{
    return VSync_Advance(&m_Clock);
}

static void M_Site(void *context, const uint8_t id)
{
    if (id == 0 && !m_Ready) {
        M_Setup();
    } else if (id == 2) {
        uint8_t modifiers;
        Dosbox_Read(0, 0x053a, &modifiers, 1);
        modifiers = (uint8_t)((modifiers & 0xfeu)
                              | ((Dosbox_Buttons() & M_focus) != 0 ? 1u : 0u));
        Dosbox_Write(0, 0x053a, &modifiers, 1);
    }
}

static void M_Sample(void *context, uint32_t *const row)
{
    ASSERT(m_Ready);
    uint8_t focus;
    Dosbox_Read(
        m_CodeSegment, (uint16_t)(m_CodeOffset + M_FOCUS_OFFSET), &focus, 1);
    row[TH04_COLUMN_actions] = M_ReadWord(m_Data, m_InputOffset);
    row[TH04_COLUMN_focus] = focus & 1u;
    row[TH04_COLUMN_random_result] =
        M_ReadWord(m_CodeSegment, (uint16_t)(m_CodeOffset + M_RESULT_OFFSET));
}

static const DOSBOX_PORT m_Port = {
    .port = {
        .game = &g_Th04Harness,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
    },
    .programs = m_Programs,
    .program_count = ARRAY_SIZE(m_Programs),
    .sites = m_Sites,
    .site_count = ARRAY_SIZE(m_Sites),
    .keys = m_Keys,
    .key_count = ARRAY_SIZE(m_Keys),
    .advance = M_Advance,
    .on_site = M_Site,
};

[[gnu::visibility("default")]] const DOSBOX_GUEST *Dosbox_Attach(
    const DOSBOX_HOST *const host, const int argc, char **const argv)
{
    return Dosbox_Start(&m_Port, host, argc, argv);
}
