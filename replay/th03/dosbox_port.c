#include "replay/dosbox/dosbox.h"
#include "replay/th03/harness.h"

#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/hash/crc32.h"
#include "pc98/vsync.h"

#include <string.h>
#include <time.h>

extern const uint8_t g_Th03Launcher[];
extern const size_t g_Th03LauncherSize;

typedef struct {
    uint16_t data;
    uint16_t count;
    uint16_t input;
    uint16_t resident;
} PROGRAM_OFFSETS;

static const PROGRAM_OFFSETS m_Offsets[] = {
    { 0x0d7f, 0x11e8, 0x1aa2, 0x2464 },
    { 0x0e3f, 0x144e, 0x1d08, 0x21ea },
    { 0x1d56, 0x11ea, 0x1a96, 0x1d90 },
};

static STAGED_FILE m_Launcher;
static VSYNC_CLOCK m_Clock;
static uint64_t m_Frame;
static bool m_Started;
static uint32_t m_ReferenceProfile;
static uint32_t m_PmdBase;
static const char *const m_Programs[] = { "OP.BAK", "MAINL.EXE", "MAIN.EXE" };
static const DOSBOX_SITE m_Sites[] = {
    { 0, DOSBOX_SITE_VSYNC, 0x0beb, 0x02fd, false, 0 },
    { 0, DOSBOX_SITE_VSYNC, 0x0beb, 0x0ce5, false, 1 },
    { 0, DOSBOX_SITE_CALL, 0x0990, 0x007f, false, 2 },
    { 0, DOSBOX_SITE_VSYNC, 0x0990, 0x1bc6, false, 3 },
    { 0, DOSBOX_SITE_VSYNC, 0x0990, 0x22bc, false, 4 },
    { 0, DOSBOX_SITE_VSYNC, 0x0990, 0x242e, false, 5 },
    { 0, DOSBOX_SITE_VSYNC, 0x0990, 0x2554, false, 6 },
    { 0, DOSBOX_SITE_VBLANK_END, 0, 0x23cf, false, 7 },
    { 0, DOSBOX_SITE_VSYNC, 0, 0x23d9, false, 8 },
    { 0, DOSBOX_SITE_VSYNC, 0, 0x23e3, false, 9 },
    { 0, DOSBOX_SITE_VSYNC, 0x0990, 0x163a, false, 10 },
    { 1, DOSBOX_SITE_VSYNC, 0x0c7e, 0x0381, false, 11 },
    { 1, DOSBOX_SITE_VBLANK_END, 0, 0x2073, false, 12 },
    { 1, DOSBOX_SITE_VSYNC, 0, 0x207d, false, 13 },
    { 1, DOSBOX_SITE_VSYNC, 0, 0x2087, false, 14 },
    { 1, DOSBOX_SITE_VSYNC, 0x095f, 0x0657, false, 15 },
    { 1, DOSBOX_SITE_POLL, 0x095f, 0x066c, false, 16 },
    { 2, DOSBOX_SITE_VSYNC, 0x0e8f, 0x0196, false, 17 },
    { 2, DOSBOX_SITE_VSYNC, 0x096e, 0x0308, false, 18 },
    { 2, DOSBOX_SITE_VBLANK_END, 0, 0x2201, false, 19 },
    { 2, DOSBOX_SITE_VSYNC, 0, 0x220b, false, 20 },
    { 2, DOSBOX_SITE_VSYNC, 0, 0x2215, false, 21 },
    { 1, DOSBOX_SITE_CALL, 0, 0x8c12, false, 22 },
    { 2, DOSBOX_SITE_CALL, 0, 0x8d44, false, 23 },
    { 1, DOSBOX_SITE_VSYNC, 0x095f, 0x2713, false, 24 },
    { 1, DOSBOX_SITE_POLL, 0x0c7e, 0x0c47, false, 25 },
    { 1, DOSBOX_SITE_POLL, 0x0c7e, 0x009b, false, 26 },
};

#define M_BUTTON(name, mask) M_##name = mask,
#define M_ALIAS(name, action, mask) M_##name = mask,
enum { TH03_BUTTONS(M_BUTTON, M_ALIAS) };
#undef M_ALIAS
#undef M_BUTTON

static const DOSBOX_KEY m_Keys[] = {
    { M_up, 0x3a, 0 },
    { M_down, 0x3d, 0 },
    { M_left | M_p2_shot, 0x3b, 0 },
    { M_right | M_p2_bomb, 0x3c, 0 },
    { M_space, 0x34, ' ' },
    { M_cancel, 0, 0x1b },
    { M_ok, 0x1c, '\r' },
    { M_q, 0x10, 'q' },
    { M_shot, 0x29, 'z' },
    { M_bomb, 0x2a, 'x' },
    { M_p1_up, 0x14, 't' },
    { M_p1_down, 0x2d, 'b' },
    { M_p1_left, 0x20, 'f' },
    { M_p1_right, 0x22, 'h' },
    { M_p1_up_left, 0x13, 'r' },
    { M_p1_up_right, 0x15, 'y' },
    { M_p1_down_left, 0x2c, 'v' },
    { M_p1_down_right, 0x2e, 'n' },
    { M_p2_up, 0x43, '8' },
    { M_p2_down, 0x4b, '2' },
    { M_p2_left, 0x46, '4' },
    { M_p2_right, 0x48, '6' },
    { M_p2_up_left, 0x42, '7' },
    { M_p2_up_right, 0x44, '9' },
    { M_p2_down_left, 0x4a, '1' },
    { M_p2_down_right, 0x4c, '3' },
};

static uint16_t M_Word(const uint16_t segment, const uint16_t offset)
{
    uint8_t bytes[2];
    Dosbox_Read(segment, offset, bytes, sizeof(bytes));
    return (uint16_t)(bytes[0] | (uint16_t)bytes[1] << 8);
}

static uint8_t M_Byte(const uint16_t segment, const uint16_t offset)
{
    uint8_t value;
    Dosbox_Read(segment, offset, &value, 1);
    return value;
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

static void M_OnLoad(void *context, const char *const name, const uint16_t psp)
{
    if (strcmp(name, "PMD.COM") == 0) {
        m_PmdBase = (uint32_t)psp * 16;
        Dosbox_ObserveSite(m_PmdBase + 0x3dee);
    }
}

static void M_ObserveSite(void *context, const uint32_t address)
{
    if (m_PmdBase == 0 || address != m_PmdBase + 0x3dee) {
        return;
    }
    const DOSBOX_REGS regs = Dosbox_Regs();
    if (regs.dx == 0x18a && regs.ax == 0x273f) {
        Dosbox_PinClock();
        Dosbox_RemoveObserver(address);
    }
}

static void M_Seed(void *context)
{
    memset(&m_Clock, 0, sizeof(m_Clock));
    m_Started = false;
    m_Frame = 0;
    size_t count;
    const STAGED_FILE *const files = Dosbox_Staged(&count);
    m_ReferenceProfile = Th03_ReferenceProfile(files, count);
}

static bool M_Advance(void *context)
{
    Dosbox_RecordClock(
        TH03_CLOCK_FRAME,
        Dosbox_IsClockPinned() ? Dosbox_Now() : m_Frame * 1000000 / 60);
    m_Frame++;
    Dosbox_RecordClock(TH03_CLOCK_ORIGIN, 0);
    const time_t now = time(nullptr);
    const struct tm *const date = localtime(&now);
    if (date != nullptr) {
        uint32_t year = 1900 + (uint32_t)date->tm_year % 100;
        if (year < 1980) {
            year += 100;
        }
        Dosbox_RecordDate(
            year * 10000 + (uint32_t)(date->tm_mon + 1) * 100
            + (uint32_t)date->tm_mday);
    }
    return VSync_Advance(&m_Clock);
}

static void M_OpenProgram(void)
{
    const DOSBOX_REGS regs = Dosbox_Regs();
    char path[80];
    Dosbox_Read(regs.ds, regs.dx, path, sizeof(path) - 1);
    path[sizeof(path) - 1] = '\0';
    const size_t size = strlen(path);
    if (size >= 6 && Str_EqualIgnoreCase(path + size - 6, "op.exe")
        && (size == 6 || path[size - 7] == '\\' || path[size - 7] == '/'
            || path[size - 7] == ':')) {
        Dosbox_Write(regs.ds, (uint16_t)(regs.dx + size - 3), "BAK", 3);
    }
}

static void M_Site(void *context, uint8_t id)
{
    if (id == 22 || id == 23) {
        M_OpenProgram();
        return;
    }
    if (m_Started) {
        return;
    }
    const uint16_t data = (uint16_t)(Dosbox_LoadSegment() + 0x0d7f);
    const uint16_t offset = M_Word(data, 0x2464);
    const uint16_t segment = M_Word(data, 0x2466);
    if (segment == 0) {
        return;
    }
    m_Started = true;
    static const struct {
        uint8_t offset;
        uint8_t size;
    } fields[TH03_START_COUNT] = {
        [TH03_START_seed] = { 0x10, 4 },
        [TH03_START_mode] = { 0x28, 1 },
        [TH03_START_p1_character] = { 0x0c, 1 },
        [TH03_START_p2_character] = { 0x0d, 1 },
        [TH03_START_rank] = { 0x0b, 1 },
        [TH03_START_music] = { 0x15, 1 },
        [TH03_START_keys] = { 0x16, 1 },
    };
    size_t count;
    const START_VALUE *const starts = Dosbox_Starts(&count);
    for (size_t i = 0; i < count; i++) {
        const uint32_t field = starts[i].field;
        uint8_t bytes[4];
        for (size_t j = 0; j < sizeof(bytes); j++) {
            bytes[j] = (uint8_t)(starts[i].value >> (j * 8));
        }
        Dosbox_Write(
            segment, (uint16_t)(offset + fields[field].offset), bytes,
            fields[field].size);
    }
}

static void M_Sample(void *context, uint32_t *const row)
{
    memset(row, 0, TH03_COLUMN_COUNT * sizeof(*row));
    row[TH03_COLUMN_buttons] = Dosbox_Buttons();
    const uint8_t program = (uint8_t)Dosbox_Program();
    const PROGRAM_OFFSETS *const offsets = &m_Offsets[program];
    row[TH03_COLUMN_program] = program + 1;
    row[TH03_COLUMN_font_profile] = TH03_FONT_PROFILE_SHINONOME;
    row[TH03_COLUMN_reference_profile] = m_ReferenceProfile;
    const uint16_t data = (uint16_t)(Dosbox_LoadSegment() + offsets->data);
    row[TH03_COLUMN_count1] = M_Word(data, offsets->count);
    row[TH03_COLUMN_count2] = M_Word(data, offsets->count + 2);
    row[TH03_COLUMN_single] = M_Word(data, offsets->input + 4);
    row[TH03_COLUMN_p1_input] = M_Word(data, offsets->input);
    row[TH03_COLUMN_p2_input] = M_Word(data, offsets->input + 2);
    const uint16_t pointer = offsets->resident;
    const uint16_t offset = M_Word(data, pointer);
    const uint16_t segment = M_Word(data, pointer + 2);
    row[TH03_COLUMN_seed] = M_Dword(segment, (uint16_t)(offset + 0x10));
    row[TH03_COLUMN_mode] = M_Byte(segment, (uint16_t)(offset + 0x28));
    row[TH03_COLUMN_p1_character] = M_Byte(segment, (uint16_t)(offset + 0x0c));
    row[TH03_COLUMN_p2_character] = M_Byte(segment, (uint16_t)(offset + 0x0d));
    row[TH03_COLUMN_rank] = M_Byte(segment, (uint16_t)(offset + 0x0b));
    row[TH03_COLUMN_music] = M_Byte(segment, (uint16_t)(offset + 0x15));
    row[TH03_COLUMN_keys] = M_Byte(segment, (uint16_t)(offset + 0x16));
    row[TH03_COLUMN_stage] = M_Byte(segment, (uint16_t)(offset + 0x33));
    row[TH03_COLUMN_lives] = M_Byte(segment, (uint16_t)(offset + 0x34));
    row[TH03_COLUMN_credits] = M_Byte(segment, (uint16_t)(offset + 0x36));
    row[TH03_COLUMN_winner] = M_Byte(segment, (uint16_t)(offset + 0x17));
    if (program == 2) {
        row[TH03_COLUMN_round] = M_Byte(data, 0x3283);
        row[TH03_COLUMN_p1_wins] = M_Byte(data, 0x6612);
        row[TH03_COLUMN_p1_x] = M_Word(data, 0x65a6);
        row[TH03_COLUMN_p1_y] = M_Word(data, 0x65a8);
        row[TH03_COLUMN_p1_halfhearts] = M_Byte(data, 0x65ad);
        row[TH03_COLUMN_p1_gauge_charged] = M_Word(data, 0x65be);
        row[TH03_COLUMN_p1_gauge_available] = M_Word(data, 0x65c0);
        row[TH03_COLUMN_p1_bombs] = M_Byte(data, 0x65c3);
        row[TH03_COLUMN_p1_hyper] = M_Byte(data, 0x65c4) != 0;
        uint32_t p1_score = 0;
        for (uint16_t digit = 8; digit > 0; digit--) {
            p1_score =
                p1_score * 10 + M_Byte(data, (uint16_t)(0x4b64 + digit - 1));
        }
        row[TH03_COLUMN_p1_score] = p1_score;
        row[TH03_COLUMN_p2_wins] = M_Byte(data, 0x6692);
        row[TH03_COLUMN_p2_x] = M_Word(data, 0x6626);
        row[TH03_COLUMN_p2_y] = M_Word(data, 0x6628);
        row[TH03_COLUMN_p2_halfhearts] = M_Byte(data, 0x662d);
        row[TH03_COLUMN_p2_gauge_charged] = M_Word(data, 0x663e);
        row[TH03_COLUMN_p2_gauge_available] = M_Word(data, 0x6640);
        row[TH03_COLUMN_p2_bombs] = M_Byte(data, 0x6643);
        row[TH03_COLUMN_p2_hyper] = M_Byte(data, 0x6644) != 0;
        uint32_t p2_score = 0;
        for (uint16_t digit = 8; digit > 0; digit--) {
            p2_score =
                p2_score * 10 + M_Byte(data, (uint16_t)(0x4b6c + digit - 1));
        }
        row[TH03_COLUMN_p2_score] = p2_score;
        uint8_t ring[256];
        Dosbox_Read(data, 0x1e52, ring, sizeof(ring));
        row[TH03_COLUMN_battle_frame] = M_Dword(data, 0x6592);
        row[TH03_COLUMN_result_frame] = M_Word(data, 0x6596);
        row[TH03_COLUMN_random_seed] = M_Dword(data, 0x0312);
        row[TH03_COLUMN_random_ring_crc] = Crc32_Compute(ring, sizeof(ring));
        row[TH03_COLUMN_random_cursor] = M_Byte(data, 0x1f52);
    }
}

static const DOSBOX_PORT m_Port = {
    .port = {
        .game = &g_Th03Harness,
        .sample = M_Sample,
        .idle = M_Idle,
        .seed = M_Seed,
        .files = &m_Launcher,
        .file_count = 1,
    },
    .programs = m_Programs,
    .program_count = ARRAY_SIZE(m_Programs),
    .sites = m_Sites,
    .site_count = ARRAY_SIZE(m_Sites),
    .keys = m_Keys,
    .key_count = ARRAY_SIZE(m_Keys),
    .advance = M_Advance,
    .on_site = M_Site,
    .on_load = M_OnLoad,
    .observe_site = M_ObserveSite,
};

[[gnu::visibility("default")]] const DOSBOX_GUEST *Dosbox_Attach(
    const DOSBOX_HOST *const host, const int argc, char **const argv)
{
    m_Launcher.path = "LAUNCH.COM";
    m_Launcher.data = g_Th03Launcher;
    m_Launcher.size = g_Th03LauncherSize;
    return Dosbox_Start(&m_Port, host, argc, argv);
}
