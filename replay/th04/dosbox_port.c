#include "replay/dosbox/dosbox.h"
#include "replay/th04/harness.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "core/hash/crc32.h"
#include "pc98/vsync.h"

#include <string.h>

typedef struct {
    uint16_t count;
    uint16_t input;
    uint16_t resident;
    uint16_t random;
} PROGRAM_OFFSETS;

static const PROGRAM_OFFSETS m_Offsets[] = {
    { 0x1ac6, 0x2710, 0x1a64, 0x05c4 },
    { 0x2ab2, 0x3974, 0xba86, 0x03e2 },
    { 0x0efa, 0x1b42, 0x0e9e, 0x0170 },
};

static const char *const m_Programs[] = { "OP.EXE", "MAIN.EXE", "MAINE.EXE" };

#define M_SITE(program_, kind_, address_, id_)                                 \
    { program_, kind_, (address_) >> 4, (address_) & 15, false, id_ }

static const DOSBOX_SITE m_Sites[] = {
    M_SITE(0, DOSBOX_SITE_CALL, 0xb377, 0),
    M_SITE(0, DOSBOX_SITE_VBLANK_END, 0x2657, 0),
    M_SITE(0, DOSBOX_SITE_VSYNC, 0x2661, 0),
    M_SITE(0, DOSBOX_SITE_VSYNC, 0x266b, 0),
    M_SITE(0, DOSBOX_SITE_VSYNC, 0xda4a, 0),
    M_SITE(0, DOSBOX_SITE_VSYNC, 0xe6ed, 0),
    M_SITE(0, DOSBOX_SITE_VSYNC, 0xbe27, 0),
    M_SITE(0, DOSBOX_SITE_EVENT, 0xddab, 0),
    M_SITE(0, DOSBOX_SITE_CALL, 0xe1dc, 1),
    M_SITE(0, DOSBOX_SITE_CALL, 0xe1e4, 1),
    M_SITE(1, DOSBOX_SITE_CALL, 0xab0c, 0),
    M_SITE(1, DOSBOX_SITE_VBLANK_END, 0x2471, 0),
    M_SITE(1, DOSBOX_SITE_VSYNC, 0x247b, 0),
    M_SITE(1, DOSBOX_SITE_VSYNC, 0x2485, 0),
    M_SITE(1, DOSBOX_SITE_VSYNC, 0x131c6, 0),
    M_SITE(1, DOSBOX_SITE_VSYNC, 0xaafc, 0),
    M_SITE(1, DOSBOX_SITE_VSYNC, 0xb15c, 0),
    M_SITE(1, DOSBOX_SITE_POLL, 0xb2e1, 0),
    M_SITE(1, DOSBOX_SITE_POLL, 0xb3b1, 0),
    M_SITE(1, DOSBOX_SITE_CALL, 0x1379c, 1),
    M_SITE(1, DOSBOX_SITE_CALL, 0x137a4, 1),
    M_SITE(2, DOSBOX_SITE_CALL, 0xa102, 0),
    M_SITE(2, DOSBOX_SITE_VBLANK_END, 0x2215, 0),
    M_SITE(2, DOSBOX_SITE_VSYNC, 0x221f, 0),
    M_SITE(2, DOSBOX_SITE_VSYNC, 0x2229, 0),
    M_SITE(2, DOSBOX_SITE_VSYNC, 0xccb2, 0),
    M_SITE(2, DOSBOX_SITE_VSYNC, 0xb2ed, 0),
    M_SITE(2, DOSBOX_SITE_VSYNC, 0xb37a, 0),
    M_SITE(2, DOSBOX_SITE_VSYNC, 0xb41b, 0),
    M_SITE(2, DOSBOX_SITE_EVENT, 0xd071, 0),
    M_SITE(2, DOSBOX_SITE_CALL, 0xd48a, 1),
    M_SITE(2, DOSBOX_SITE_CALL, 0xd492, 1),
};
#undef M_SITE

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
    { M_focus, 0x70, 0 },
};

static VSYNC_CLOCK m_Clock;
static uint64_t m_Frame;
static uint32_t m_PmdBase;
static bool m_PmdPinned;
static uint16_t m_Data;
static bool m_Ready;

static uint8_t M_Byte(const uint16_t segment, const uint16_t offset)
{
    uint8_t value;
    Dosbox_Read(segment, offset, &value, sizeof(value));
    return value;
}

static uint16_t M_Word(const uint16_t segment, const uint16_t offset)
{
    uint8_t bytes[2];
    Dosbox_Read(segment, offset, bytes, sizeof(bytes));
    return (uint16_t)(bytes[0] | (uint16_t)bytes[1] << 8);
}

static uint32_t M_Dword(const uint16_t segment, const uint16_t offset)
{
    return M_Word(segment, offset)
        | (uint32_t)M_Word(segment, (uint16_t)(offset + 2)) << 16;
}

static bool M_Idle(void *context)
{
    return false;
}

static void M_Seed(void *context)
{
    memset(&m_Clock, 0, sizeof(m_Clock));
    m_Data = 0;
    m_Ready = false;
    m_Frame = 0;
}

static bool M_Advance(void *context)
{
    Dosbox_RecordClock(
        TH04_CLOCK_FRAME,
        Dosbox_IsClockPinned() ? Dosbox_Now() : m_Frame * 1000000 / 60);
    m_Frame++;
    Dosbox_RecordClock(TH04_CLOCK_ORIGIN, 0);
    return VSync_Advance(&m_Clock);
}

static void M_OnLoad(void *context, const char *const name, const uint16_t psp)
{
    if (strcmp(name, "PMD86.COM") == 0) {
        m_PmdBase = (uint32_t)psp * 16;
        Dosbox_ObserveSite(m_PmdBase + 0x5409);
    }
}

static void M_ObserveSite(void *context, const uint32_t address)
{
    if (m_PmdBase != 0 && address == m_PmdBase + 0x5409) {
        const DOSBOX_REGS regs = Dosbox_Regs();
        if (regs.dx == 0x18a && regs.ax == 0x273f) {
            Dosbox_PinClock();
            m_PmdPinned = true;
            Dosbox_RemoveObserver(address);
        }
    }
}

static void M_Exec(void *context, uint8_t program)
{
    m_Data = 0;
    m_Ready = false;
}

static void M_Site(void *context, const uint8_t id)
{
    if (id == 0) {
        ASSERT(!Dosbox_IsClockPinned() || m_PmdPinned);
        m_Data = Dosbox_Regs().ds;
        m_Ready = true;
    } else if (id == 1) {
        uint8_t modifiers = M_Byte(0, 0x053a);
        modifiers = (uint8_t)((modifiers & 0xfeu)
                              | ((Dosbox_Buttons() & M_focus) != 0 ? 1u : 0u));
        Dosbox_Write(0, 0x053a, &modifiers, sizeof(modifiers));
    }
}

static void M_Sample(void *context, uint32_t *const row)
{
    ASSERT(m_Ready);
    const int32_t program = Dosbox_Program();
    ASSERT(program >= 0 && (size_t)program < ARRAY_SIZE(m_Offsets));
    const PROGRAM_OFFSETS *const offsets = &m_Offsets[program];
    const uint16_t resident_offset = M_Word(m_Data, offsets->resident);
    const uint16_t resident_segment = M_Word(m_Data, offsets->resident + 2);
    ASSERT(resident_segment != 0);
    uint8_t resident[256];
    Dosbox_Read(resident_segment, resident_offset, resident, sizeof(resident));
    memset(row, 0, TH04_COLUMN_COUNT * sizeof(*row));
    row[TH04_COLUMN_buttons] = Dosbox_Buttons();
    row[TH04_COLUMN_program] = (uint32_t)program;
    row[TH04_COLUMN_count1] = M_Word(m_Data, offsets->count);
    row[TH04_COLUMN_count2] = M_Word(m_Data, offsets->count + 2);
    row[TH04_COLUMN_actions] = M_Word(m_Data, offsets->input);
    row[TH04_COLUMN_focus] = M_Byte(m_Data, offsets->input + 2) != 0;
    row[TH04_COLUMN_menu_seed] =
        M_Dword(resident_segment, resident_offset + 0x14);
    row[TH04_COLUMN_random_seed] = M_Dword(m_Data, offsets->random);
    uint8_t ring[256] = {};
    if (program == 1) {
        Dosbox_Read(m_Data, 0x3dcc, ring, sizeof(ring));
        row[TH04_COLUMN_random_cursor] = M_Byte(m_Data, 0x3ecc);
    }
    row[TH04_COLUMN_random_ring_crc] = Crc32_Compute(ring, sizeof(ring));
    row[TH04_COLUMN_rank] = resident[0x0f] == 255 ? 1 : resident[0x0f];
    row[TH04_COLUMN_music] = resident[0x10];
    row[TH04_COLUMN_effects] = resident[0x18];
    row[TH04_COLUMN_turbo] = resident[0x49] != 0;
    row[TH04_COLUMN_character] =
        resident[0x12] >= '0' ? resident[0x12] - '0' : 0;
    row[TH04_COLUMN_shot] = resident[0x19];
    row[TH04_COLUMN_stage] = resident[0x11];
    row[TH04_COLUMN_resource_stage] =
        resident[0x13] >= '0' ? resident[0x13] - '0' : 0;
    row[TH04_COLUMN_lives] = resident[0x0b];
    row[TH04_COLUMN_bombs] = resident[0x0d];
    row[TH04_COLUMN_graze] = M_Word(resident_segment, resident_offset + 0x38);
    row[TH04_COLUMN_misses] = resident[0x31];
    row[TH04_COLUMN_bombs_used] = resident[0x32];
    row[TH04_COLUMN_demo] = resident[0x3e];
    row[TH04_COLUMN_end_sequence] = resident[0x30];
    row[TH04_COLUMN_ending_type] =
        resident[0x30] == 0xff || resident[0x30] == 0xfe ? resident[0x25] : 0;
    row[TH04_COLUMN_logo_shown] = resident[0x48] != 0;
    uint8_t score[8];
    memcpy(score, resident + 0x1d, sizeof(score));
    if (program == 1) {
        row[TH04_COLUMN_gameplay_active] = 1;
        row[TH04_COLUMN_actors_active] = 1;
        row[TH04_COLUMN_frame] = M_Word(m_Data, 0x538a);
        row[TH04_COLUMN_std_frames] = M_Word(m_Data, 0x1868);
        row[TH04_COLUMN_total_frames] = M_Dword(m_Data, 0x1864);
        row[TH04_COLUMN_slow_frames] = M_Dword(m_Data, 0x1860);
        row[TH04_COLUMN_gameplay_rank] = M_Byte(m_Data, 0x4348);
        row[TH04_COLUMN_slowdown] = M_Word(m_Data, 0x5390);
        row[TH04_COLUMN_scroll_active] = M_Byte(m_Data, 0x427c) != 0;
        row[TH04_COLUMN_player_x] = M_Word(m_Data, 0x464e);
        row[TH04_COLUMN_player_y] = M_Word(m_Data, 0x4650);
        row[TH04_COLUMN_options_x] = M_Word(m_Data, 0x466c);
        row[TH04_COLUMN_options_y] = M_Word(m_Data, 0x466e);
        row[TH04_COLUMN_hit] = M_Byte(m_Data, 0x4669) != 0;
        row[TH04_COLUMN_miss_time] = M_Byte(m_Data, 0x466a);
        row[TH04_COLUMN_invincibility] = M_Byte(m_Data, 0x4662);
        row[TH04_COLUMN_power] = M_Byte(m_Data, 0x4664);
        row[TH04_COLUMN_shot_level] = M_Byte(m_Data, 0x4665);
        row[TH04_COLUMN_overflow] = M_Word(m_Data, 0x2396);
        row[TH04_COLUMN_boss_phase] = M_Byte(m_Data, 0x53d9);
        row[TH04_COLUMN_midboss_active] = M_Byte(m_Data, 0x46b2) != 0;
        row[TH04_COLUMN_bomb_active] = M_Byte(m_Data, 0x4368) != 0;
        Dosbox_Read(m_Data, 0x4349, score, sizeof(score));
    }
    row[TH04_COLUMN_score0] = score[0];
    row[TH04_COLUMN_score1] = score[1];
    row[TH04_COLUMN_score2] = score[2];
    row[TH04_COLUMN_score3] = score[3];
    row[TH04_COLUMN_score4] = score[4];
    row[TH04_COLUMN_score5] = score[5];
    row[TH04_COLUMN_score6] = score[6];
    row[TH04_COLUMN_score7] = score[7];
}

static void M_FrameEnd(void *context)
{
    Dosbox_RecordClock(TH04_CLOCK_SCANOUT, Dosbox_Now());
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
    .on_exec = M_Exec,
    .on_load = M_OnLoad,
    .observe_site = M_ObserveSite,
    .on_frame_end = M_FrameEnd,
};

[[gnu::visibility("default")]] const DOSBOX_GUEST *Dosbox_Attach(
    const DOSBOX_HOST *const host, const int argc, char **const argv)
{
    return Dosbox_Start(&m_Port, host, argc, argv);
}
