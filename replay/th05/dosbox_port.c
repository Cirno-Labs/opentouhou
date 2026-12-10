#include "replay/dosbox/dosbox.h"
#include "replay/th05/harness.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "core/hash/crc32.h"
#include "pc98/vsync.h"

#include <string.h>

// Gives the data offsets of a program, from DGROUP: master.lib's VSync
// counters, the input latch and its focus byte, the resident pointer and
// master.lib's random seed.
typedef struct {
    uint16_t count;
    uint16_t input;
    uint16_t resident;
    uint16_t random;
} PROGRAM_OFFSETS;

static const PROGRAM_OFFSETS m_Offsets[] = {
    { 0x2e4e, 0x3a92, 0x2dec, 0x058c },
};

static const char *const m_Programs[] = { "OP.EXE" };

#define M_SITE(program_, kind_, address_, id_)                                 \
    { program_, kind_, (address_) >> 4, (address_) & 15, false, id_ }

// OP's main, vsync_wait, frame_delay, the setup's wait for a key change,
// the opening's wait for two VSyncs, snd_delay_until_measure and both
// entries of input_sense.
static const DOSBOX_SITE m_Sites[] = {
    M_SITE(0, DOSBOX_SITE_CALL, 0xaf49, 0),
    M_SITE(0, DOSBOX_SITE_VBLANK_END, 0x2267, 0),
    M_SITE(0, DOSBOX_SITE_VSYNC, 0x2271, 0),
    M_SITE(0, DOSBOX_SITE_VSYNC, 0x227b, 0),
    M_SITE(0, DOSBOX_SITE_VSYNC, 0xe16e, 0),
    M_SITE(0, DOSBOX_SITE_POLL, 0xe0ad, 0),
    M_SITE(0, DOSBOX_SITE_VSYNC, 0xe0c1, 0),
    M_SITE(0, DOSBOX_SITE_VSYNC, 0xb9e7, 0),
    M_SITE(0, DOSBOX_SITE_EVENT, 0xe10c, 0),
    M_SITE(0, DOSBOX_SITE_CALL, 0xdf8e, 1),
    M_SITE(0, DOSBOX_SITE_CALL, 0xdf96, 1),
};
#undef M_SITE

#define M_BUTTON(name, mask) M_##name = mask,
enum { TH05_BUTTONS(M_BUTTON) };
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
        TH05_CLOCK_FRAME,
        Dosbox_IsClockPinned() ? Dosbox_Now() : m_Frame * 1000000 / 60);
    m_Frame++;
    Dosbox_RecordClock(TH05_CLOCK_ORIGIN, 0);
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

// Takes DGROUP at main, and holds SHIFT, which input_sense reads through
// INT 18h AH=02h, while focus is held.
static void M_Site(void *context, const uint8_t id)
{
    if (id == 0) {
        ASSERT(!Dosbox_IsClockPinned() || m_PmdPinned);
        m_Data = Dosbox_Regs().ds;
        m_Ready = true;
    } else if (id == 1) {
        const bool focus = (Dosbox_Buttons() & M_focus) != 0;
        const uint8_t shift = M_Byte(0, 0x053a);
        const uint8_t modifiers = (uint8_t)((shift & 0xfeu) | (focus ? 1 : 0));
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
    const uint16_t resident_segment =
        M_Word(m_Data, (uint16_t)(offsets->resident + 2));
    ASSERT(resident_segment != 0);
    uint8_t resident[256] = {};
    Dosbox_Read(resident_segment, resident_offset, resident, sizeof(resident));
    const uint16_t focus = (uint16_t)(offsets->input + 2);
    const uint8_t ring[256] = {};
    memset(row, 0, TH05_COLUMN_COUNT * sizeof(*row));
    row[TH05_COLUMN_buttons] = Dosbox_Buttons();
    row[TH05_COLUMN_program] = (uint32_t)program;
    row[TH05_COLUMN_count1] = M_Word(m_Data, offsets->count);
    row[TH05_COLUMN_count2] = M_Word(m_Data, (uint16_t)(offsets->count + 2));
    row[TH05_COLUMN_actions] = M_Word(m_Data, offsets->input);
    row[TH05_COLUMN_focus] = M_Byte(m_Data, focus) != 0;
    row[TH05_COLUMN_menu_seed] =
        M_Dword(resident_segment, (uint16_t)(resident_offset + 0x28));
    row[TH05_COLUMN_random_seed] = M_Dword(m_Data, offsets->random);
    row[TH05_COLUMN_random_ring_crc] = Crc32_Compute(ring, sizeof(ring));
    row[TH05_COLUMN_rank] = resident[0x11] == 255 ? 1 : resident[0x11];
    row[TH05_COLUMN_lives] = resident[0x0f];
    row[TH05_COLUMN_bombs] = resident[0x10];
    row[TH05_COLUMN_music] = resident[0x12];
    row[TH05_COLUMN_effects] = resident[0x15];
    row[TH05_COLUMN_turbo] = resident[0x16] != 0;
    row[TH05_COLUMN_character] = resident[0x14];
    row[TH05_COLUMN_demo] = resident[0x1f];
    row[TH05_COLUMN_logo_shown] = resident[0x0a] != 0;
    row[TH05_COLUMN_score0] = resident[0x20];
    row[TH05_COLUMN_score1] = resident[0x21];
    row[TH05_COLUMN_score2] = resident[0x22];
    row[TH05_COLUMN_score3] = resident[0x23];
    row[TH05_COLUMN_score4] = resident[0x24];
    row[TH05_COLUMN_score5] = resident[0x25];
    row[TH05_COLUMN_score6] = resident[0x26];
    row[TH05_COLUMN_score7] = resident[0x27];
}

static void M_FrameEnd(void *context)
{
    Dosbox_RecordClock(TH05_CLOCK_SCANOUT, Dosbox_Now());
}

static const DOSBOX_PORT m_Port = {
    .port = {
        .game = &g_Th05Harness,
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
