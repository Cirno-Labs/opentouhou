#include "replay/dosbox/dosbox.h"
#include "tests/test.h"
#include "tests/test_dir.h"

#include "core/archive/formats/zip.h"
#include "core/base/utils.h"
#include "core/io/file.h"

#include <math.h>
#include <string.h>

// Drives the dosbox backend's library with a fake emulator: a guest that
// waits like Borland's frame_delay on a counter of its IRQ 2 handler, and
// the sites of the other kinds reached one at a time.

#define M_MEMORY_SIZE 0x110000
#define M_PSP 0x1000
#define M_LOAD ((M_PSP + 0x10) * 16)
#define M_TICK 8333

#define M_FLAG_CARRY 0x0001
#define M_FLAG_ZERO 0x0040

typedef enum {
    M_SITE_VSYNC = 0x10,
    M_SITE_POLL = 0x20,
    M_SITE_VBLANK_END = 0x30,
    M_SITE_DELAY = 0x40,
    M_SITE_CALL = 0x50,
} M_SITE;

static struct {
    uint8_t memory[M_MEMORY_SIZE];
    DOSBOX_REGS regs;
    uint64_t now;
    bool halted;
    uint64_t deadline;
    bool image_mounted;
    bool armed;
    bool pending;
    bool vblank;
    bool quit;
    int status;
    uint64_t timer;
    int32_t sites;
    // The guest's IRQ 2 counter.
    uint32_t count1;
    // What the port saw.
    uint32_t rows;
    uint32_t vsync_frames;
    uint32_t calls;
    // Counts the execs of FAKE.COM and holds the start value at the last.
    uint32_t execs;
    uint32_t start;
    uint8_t keys_seen;
    uint8_t keys_last;
    bool keyboard_owned;
    uint8_t keyboard[DOSBOX_KEY_BITMAP_SIZE];
    uint32_t keyboard_reads;
    const char *case_path;
    // The clock that each frame started at.
    uint64_t starts[16];
    uint32_t start_count;
} m_Fake;

static uint32_t m_Phase;

static void M_Read(const uint32_t address, void *const out, const size_t size)
{
    memcpy(out, m_Fake.memory + address, size);
}

static void M_Write(
    const uint32_t address, const void *const data, const size_t size)
{
    memcpy(m_Fake.memory + address, data, size);
}

static void M_GetRegs(DOSBOX_REGS *const out)
{
    *out = m_Fake.regs;
}

static void M_SetRegs(const DOSBOX_REGS *const regs)
{
    m_Fake.regs = *regs;
}

static void M_SetSite(const uint32_t address)
{
    m_Fake.sites++;
}

static void M_ClearSite(const uint32_t address)
{
    m_Fake.sites--;
}

static void M_OwnVsync(void)
{
}

static void M_RaiseVsync(void)
{
    m_Fake.vblank = true;
    m_Fake.pending = m_Fake.armed;
}

static void M_ClearVblank(void)
{
    m_Fake.vblank = false;
}

static bool M_VsyncPending(void)
{
    return m_Fake.pending;
}

static void M_Halt(const uint64_t deadline)
{
    m_Fake.halted = true;
    m_Fake.deadline = deadline;
}

static uint64_t M_Now(void)
{
    return m_Fake.now;
}

static void M_Render(uint32_t *const pixels)
{
    memset(pixels, 0, 640 * 400 * sizeof(*pixels));
}

static bool M_Mount(
    const char drive, const char *const base, const char *const overlay,
    const char *const *const hidden, const size_t count)
{
    char *const path = TestDir_Join(base, DOSBOX_IMAGE_FILE);
    if (File_Exists(path)) {
        READER reader;
        CHECK(Result_Ignore(Reader_OpenFile(&reader, path)));
        uint8_t bytes[5];
        Reader_ReadBytes(&reader, bytes, sizeof(bytes));
        m_Fake.image_mounted = Result_Ignore(Reader_Result(&reader))
            && memcmp(bytes, "image", sizeof(bytes)) == 0;
        Reader_Close(&reader);
    }
    Mem_Free(path);
    return drive == 'C';
}

static void M_Quit(const int status)
{
    m_Fake.quit = true;
    m_Fake.status = status;
}

static void M_SetTimer(const uint64_t period)
{
    m_Fake.timer = period;
}

static uint64_t M_PinClock(void)
{
    m_Fake.now = (m_Fake.now + 999) / 1000 * 1000;
    return m_Fake.now;
}

static void M_OwnKeyboard(void)
{
    m_Fake.keyboard_owned = true;
}

static void M_ReadKeyboard(uint8_t *const bitmap)
{
    CHECK(m_Fake.keyboard_owned);
    m_Fake.keyboard_reads++;
    memcpy(bitmap, m_Fake.keyboard, sizeof(m_Fake.keyboard));
}

static const DOSBOX_HOST m_Host = {
    .abi = DOSBOX_HOOK_ABI,
    .read = M_Read,
    .write = M_Write,
    .get_regs = M_GetRegs,
    .set_regs = M_SetRegs,
    .set_site = M_SetSite,
    .clear_site = M_ClearSite,
    .own_vsync = M_OwnVsync,
    .raise_vsync = M_RaiseVsync,
    .clear_vblank = M_ClearVblank,
    .vsync_pending = M_VsyncPending,
    .halt = M_Halt,
    .now = M_Now,
    .render = M_Render,
    .mount = M_Mount,
    .quit = M_Quit,
    .set_timer = M_SetTimer,
    .pin_clock = M_PinClock,
    .own_keyboard = M_OwnKeyboard,
    .read_keyboard = M_ReadKeyboard,
};

static const BINDING m_Bindings[] = {
    { "shot", 0x1, nullptr, 0 },   { "p2_shot", 0x2, nullptr, 0 },
    { "focus", 0x4, nullptr, 0 },  { "up", 0x8, nullptr, 0 },
    { "p2_up", 0x10, nullptr, 0 }, { "right", 0x20, nullptr, 0 },
};

static const COLUMN m_Columns[] = { { "count1", COLUMN_U32 } };
static const COLUMN m_Starts[] = { { "level", COLUMN_U32 } };

static const HARNESS_GAME m_Game = {
    .id = "fake",
    .version = "1",
    .frame_rate = 60.0,
    .width = 640,
    .height = 400,
    .draw_frames = 1,
    .bindings = m_Bindings,
    .binding_count = ARRAY_SIZE(m_Bindings),
    .columns = m_Columns,
    .column_count = ARRAY_SIZE(m_Columns),
    .columns_version = 1,
    .starts = m_Starts,
    .start_count = ARRAY_SIZE(m_Starts),
};

static void M_Sample(void *const context, uint32_t *const row)
{
    row[0] = m_Fake.count1;
    m_Fake.rows++;
    m_Fake.keys_last = m_Fake.memory[0x52a + 5];
    m_Fake.keys_seen |= m_Fake.keys_last;
}

static bool M_Idle(void *const context)
{
    return false;
}

static void M_Seed(void *const context)
{
    m_Phase = 60000 - 56423;
}

static bool M_Advance(void *const context)
{
    if (m_Fake.start_count < ARRAY_SIZE(m_Fake.starts)) {
        m_Fake.starts[m_Fake.start_count++] = Dosbox_Now();
    }
    m_Phase += 56423;
    if (m_Phase < 60000) {
        return false;
    }
    m_Phase -= 60000;
    m_Fake.vsync_frames++;
    return true;
}

static uint64_t M_DelayTime(void *const context, const uint8_t id)
{
    const DOSBOX_REGS regs = Dosbox_Regs();
    uint16_t ms;
    Dosbox_Read(regs.ss, (uint16_t)(regs.sp + 4), &ms, sizeof(ms));
    return (uint64_t)ms * 1000;
}

static void M_OnSite(void *const context, const uint8_t id)
{
    m_Fake.calls++;
}

static void M_OnExec(void *const context, const uint8_t program)
{
    size_t count;
    const START_VALUE *const starts = Dosbox_Starts(&count);
    m_Fake.execs++;
    m_Fake.start = count == 1 ? starts[0].value : 0;
}

static const char *const m_Programs[] = { "FAKE.COM" };

static const DOSBOX_SITE m_Sites[] = {
    { 0, DOSBOX_SITE_VSYNC, 0, M_SITE_VSYNC, false, 0 },
    { 0, DOSBOX_SITE_POLL, 0, M_SITE_POLL, false, 1 },
    { 0, DOSBOX_SITE_VBLANK_END, 0, M_SITE_VBLANK_END, false, 2 },
    { 0, DOSBOX_SITE_DELAY, 0, M_SITE_DELAY, true, 3 },
    { 0, DOSBOX_SITE_CALL, 0, M_SITE_CALL, false, 4 },
};

static const DOSBOX_KEY m_Keys[] = {
    { 0x3, 0x29, 'z' },  { 0x4, 0x70, 0 },  { 0x8, 0x3a, 0 },
    { 0x10, 0x43, '8' }, { 0x20, 0x3c, 0 },
};

static const DOSBOX_PORT m_Port = {
    .port = {
        .game = &m_Game,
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
    .delay_time = M_DelayTime,
    .on_site = M_OnSite,
    .on_exec = M_OnExec,
};

static void M_Write16(const uint32_t address, const uint16_t value)
{
    memcpy(m_Fake.memory + address, &value, sizeof(value));
}

static uint16_t M_Read16(const uint32_t address)
{
    uint16_t value;
    memcpy(&value, m_Fake.memory + address, sizeof(value));
    return value;
}

static void M_ResetFake(const uint64_t now)
{
    memset(&m_Fake, 0, sizeof(m_Fake));
    m_Fake.now = now;
    m_Fake.armed = true;
    m_Fake.regs.cs = M_PSP;
    m_Fake.regs.ss = M_PSP;
    m_Fake.regs.sp = 0xfffe;
    M_Write16(0x524, 0x502);
    M_Write16(0x526, 0x502);
    m_Fake.memory[M_LOAD + M_SITE_VSYNC] = 0x72;
    m_Fake.memory[M_LOAD + M_SITE_POLL] = 0x75;
    m_Fake.memory[M_LOAD + M_SITE_VBLANK_END] = 0x75;
}

// Starts a capture with the selected data and clock, then runs the guest.
static const DOSBOX_GUEST *M_StartWithDataAt(
    const char *const name, const char *script, const bool image,
    const bool pinned, const uint64_t now)
{
    M_ResetFake(now);
    char *const root = TestDir_Prepare(name);
    char *const script_path = TestDir_Join(root, "inputs.txt");
    char *const case_path = TestDir_Join(root, "case.othtc");
    m_Fake.case_path = case_path;
    char *const out = TestDir_Join(root, "out");
    if (script != nullptr) {
        TestDir_Write(script_path, script, strlen(script));
    }
    char *data = root;
    if (image) {
        data = TestDir_Join(root, "disk.hdi");
        TestDir_Write(data, "image", 5);
    }
    char *argv[] = {
        "fakedosbox", "capture", case_path,  "--data",    data,
        "--out",      out,       "--script", script_path, "--pinned-clock",
    };
    int count = (int)ARRAY_SIZE(argv) - (pinned ? 0 : 1);
    if (script == nullptr) {
        argv[7] = "--live";
        argv[8] = "--pinned-clock";
        count = pinned ? 9 : 8;
    }
    const DOSBOX_GUEST *const guest =
        Dosbox_Start(&m_Port, &m_Host, count, argv);
    CHECK(guest != nullptr);
    guest->on_start(guest->context);
    guest->on_exec(guest->context, "FAKE.COM", M_PSP);
    return guest;
}

static const DOSBOX_GUEST *M_StartAt(
    const char *const name, const char *script, const bool pinned,
    const uint64_t now)
{
    return M_StartWithDataAt(name, script, false, pinned, now);
}

static const DOSBOX_GUEST *M_StartWithData(
    const char *const name, const char *script, const bool image)
{
    return M_StartWithDataAt(name, script, image, false, 0);
}

static const DOSBOX_GUEST *M_Start(const char *const name, const char *script)
{
    return M_StartWithData(name, script, false);
}

static void M_Deliver(void)
{
    if (m_Fake.pending) {
        m_Fake.pending = false;
        m_Fake.count1++;
    }
}

// Reaches the site at offset of the load image until the library lets the
// instruction run. A halt ends at its deadline, at the next 120 Hz tick or
// at once when a VSync waits.
static void M_Arrive(const DOSBOX_GUEST *const guest, const uint32_t offset)
{
    while (true) {
        m_Fake.halted = false;
        guest->on_site(guest->context, M_LOAD + offset);
        if (m_Fake.quit || !m_Fake.halted) {
            break;
        }
        if (!m_Fake.pending) {
            const uint64_t tick = (m_Fake.now / M_TICK + 1) * M_TICK;
            m_Fake.now = tick < m_Fake.deadline ? tick : m_Fake.deadline;
        }
        M_Deliver();
    }
    M_Deliver();
}

// Waits for one VSync as frame_delay(1) does.
static void M_FrameDelay(const DOSBOX_GUEST *const guest)
{
    m_Fake.count1 = 0;
    while (true) {
        M_Deliver();
        if (m_Fake.quit || m_Fake.count1 >= 1) {
            return;
        }
        m_Fake.regs.flags = M_FLAG_CARRY;
        M_Arrive(guest, M_SITE_VSYNC);
    }
}

// Returns the emulated time at the end of frame.
static uint64_t M_FrameEnd(const uint32_t frame)
{
    return (uint64_t)((frame + 1) * 1e6 / 60.0);
}

TEST(frames_end_at_vsync_waits_on_the_virtual_clock)
{
    const DOSBOX_GUEST *const guest =
        M_Start("dosbox_frames", "frames 12\ninput 3 shot\ninput 5 none\n");
    CHECK(!Dosbox_IsClockPinned());
    uint32_t loops = 0;
    while (!m_Fake.quit && loops < 100) {
        M_FrameDelay(guest);
        loops += !m_Fake.quit;
    }
    CHECK(m_Fake.quit);
    CHECK_EQ_INT(m_Fake.status, 0);
    CHECK_EQ_INT(m_Fake.now, M_FrameEnd(11));
    CHECK_EQ_INT(m_Fake.rows, m_Fake.vsync_frames);
    CHECK(m_Fake.rows < 12);
    CHECK_EQ_INT(loops, m_Fake.rows);
    CHECK_EQ_INT(m_Fake.keys_seen, 0x02);
    CHECK_EQ_INT(m_Fake.keys_last, 0);
    CHECK(!m_Fake.keyboard_owned);
    CHECK_EQ_INT(m_Fake.keyboard_reads, 0);
    CHECK_EQ_INT(M_Read16(0x502), 0x297a);
    CHECK_EQ_INT(M_Read16(0x526), 0x504);
    CHECK_EQ_INT(m_Fake.memory[0x528], 1);
    CHECK_EQ_INT(Dosbox_LastWait(), 0);
    CHECK_EQ_INT(guest->on_shutdown(guest->context, 0), 0);
}

TEST(live_keys_are_latched_until_the_next_frame)
{
    const DOSBOX_GUEST *const guest = M_Start("dosbox_live", nullptr);
    CHECK(Dosbox_IsClockPinned());
    CHECK(m_Fake.keyboard_owned);
    CHECK_EQ_INT(m_Fake.keyboard_reads, 1);
    M_FrameDelay(guest);
    m_Fake.keyboard[0x29 >> 3] = 0x02;
    CHECK_EQ_INT(m_Fake.memory[0x52a + 5], 0);
    M_FrameDelay(guest);
    CHECK_EQ_INT(m_Fake.memory[0x52a + 5], 0x02);
    CHECK_EQ_INT(M_Read16(0x502), 0x297a);
    CHECK_EQ_INT(m_Fake.memory[0x528], 1);
    M_FrameDelay(guest);
    CHECK_EQ_INT(m_Fake.memory[0x528], 1);
    m_Fake.keyboard[0x29 >> 3] = 0;
    CHECK_EQ_INT(m_Fake.memory[0x52a + 5], 0x02);
    M_FrameDelay(guest);
    CHECK_EQ_INT(m_Fake.memory[0x52a + 5], 0);
    CHECK_EQ_INT(m_Fake.memory[0x528], 1);
    CHECK_EQ_INT(guest->on_shutdown(guest->context, 0), 0);
    READER file;
    CHECK(Result_Ignore(Reader_OpenFile(&file, m_Fake.case_path)));
    ARCHIVE *archive;
    CHECK(Result_Ignore(
        Archive_Open(&g_ZipFormat, &file, &g_HeapAllocator, &archive)));
    const ARCHIVE_ENTRY *const entry = Archive_Find(archive, "inputs.txt");
    CHECK(entry != nullptr);
    uint8_t *bytes;
    CHECK(Result_Ignore(Archive_Read(archive, entry, &bytes)));
    char *const text = Mem_AllocZ(ArchiveEntry_GetSize(entry) + 1);
    memcpy(text, bytes, ArchiveEntry_GetSize(entry));
    CHECK(strstr(text, "shot") != nullptr);
    CHECK(strstr(text, "p2_shot") != nullptr);
    CHECK(strstr(text, "none") != nullptr);
    Mem_Free(text);
    Allocator_Free(&g_HeapAllocator, bytes, ArchiveEntry_GetSize(entry));
    Archive_Close(archive);
}

TEST(live_modifiers_and_keypad_keys_keep_the_ports_bindings)
{
    const DOSBOX_GUEST *const guest = M_Start("dosbox_live_keypad", nullptr);
    M_FrameDelay(guest);
    m_Fake.keyboard[0x70 >> 3] = 1;
    M_FrameDelay(guest);
    CHECK_EQ_INT(m_Fake.memory[0x52a + (0x70 >> 3)], 1);
    CHECK_EQ_INT(m_Fake.memory[0x528], 0);
    m_Fake.keyboard[0x43 >> 3] |= 1u << (0x43 & 7);
    m_Fake.keyboard[0x48 >> 3] |= 1u << (0x48 & 7);
    M_FrameDelay(guest);
    CHECK((m_Fake.memory[0x52a + (0x43 >> 3)] & (1u << (0x43 & 7))) != 0);
    CHECK((m_Fake.memory[0x52a + (0x3a >> 3)] & (1u << (0x3a & 7))) == 0);
    CHECK((m_Fake.memory[0x52a + (0x3c >> 3)] & (1u << (0x3c & 7))) != 0);
    CHECK_EQ_INT(m_Fake.memory[0x528], 2);
    CHECK_EQ_INT(guest->on_shutdown(guest->context, 0), 0);
}

TEST(a_live_games_final_sample_replays_on_clean_exit)
{
    const DOSBOX_GUEST *guest = M_Start("dosbox_live_exit", nullptr);
    for (int i = 0; i < 4; i++) {
        M_FrameDelay(guest);
    }
    const char *const path = m_Fake.case_path;
    CHECK_EQ_INT(guest->on_shutdown(guest->context, 0), 0);
    M_ResetFake(0);
    char *const root = TestDir_Prepare("dosbox_live_exit_replay");
    char *const out = TestDir_Join(root, "out");
    char *argv[] = {
        "fakedosbox", "replay", (char *)path, "--data", root, "--out", out,
    };
    guest = Dosbox_Start(&m_Port, &m_Host, (int)ARRAY_SIZE(argv), argv);
    CHECK(guest != nullptr);
    guest->on_start(guest->context);
    guest->on_exec(guest->context, "FAKE.COM", M_PSP);
    for (int i = 0; i < 4 && !m_Fake.quit; i++) {
        M_FrameDelay(guest);
    }
    CHECK(!m_Fake.quit);
    CHECK_EQ_INT(guest->on_shutdown(guest->context, 0), 0);
    Mem_Free(out);
    Mem_Free(root);
}

// Runs a capture of script, with --pinned-clock or not, and checks that its
// frames end on the native clock.
static void M_CheckPinned(
    const char *const name, const char *const script, const bool flag)
{
    const DOSBOX_GUEST *const guest = M_StartAt(name, script, flag, 12345);
    CHECK(Dosbox_IsClockPinned());
    for (uint32_t loops = 0; !m_Fake.quit && loops < 100; loops++) {
        M_FrameDelay(guest);
    }
    CHECK_EQ_INT(m_Fake.status, 0);
    CHECK_EQ_INT(m_Fake.start_count, 8);
    for (uint32_t frame = 0; frame < m_Fake.start_count; frame++) {
        CHECK_EQ_INT(
            m_Fake.starts[frame], (uint64_t)ceil(frame * 1000.0 / 60.0) * 1000);
    }
    CHECK_EQ_INT(m_Fake.now, 13000 + 134000);
    CHECK_EQ_INT(guest->on_shutdown(guest->context, 0), 0);
}

TEST(a_pinned_clock_ends_frames_on_the_native_clock)
{
    M_CheckPinned("dosbox_pinned", "frames 8\n", true);
}

TEST(a_script_pins_the_clock_without_the_flag)
{
    M_CheckPinned(
        "dosbox_pinned_script", "backend clock pinned\nframes 8\n", false);
}

// Calls the far delay of ms with the return address 2345:1234.
static void M_CallDelay(const DOSBOX_GUEST *const guest, const uint16_t ms)
{
    m_Fake.regs.cs = M_PSP;
    m_Fake.regs.sp = 0xfff0;
    M_Write16(M_PSP * 16 + 0xfff0, 0x1234);
    M_Write16(M_PSP * 16 + 0xfff2, 0x2345);
    M_Write16(M_PSP * 16 + 0xfff4, ms);
    m_Fake.regs.ip = M_SITE_DELAY;
    M_Arrive(guest, M_SITE_DELAY);
    CHECK_EQ_INT(m_Fake.regs.ip, 0x1234);
    CHECK_EQ_INT(m_Fake.regs.cs, 0x2345);
    CHECK_EQ_INT(m_Fake.regs.sp, 0xfff4);
}

TEST(a_delay_waits_its_time_and_returns_far)
{
    const DOSBOX_GUEST *const guest = M_Start("dosbox_delay", "frames 100\n");
    M_FrameDelay(guest);
    M_FrameDelay(guest);
    CHECK_EQ_INT(m_Fake.now, M_FrameEnd(1));
    const uint32_t rows = m_Fake.rows;
    M_CallDelay(guest, 10);
    CHECK_EQ_INT(m_Fake.now, M_FrameEnd(1) + 10000);
    CHECK_EQ_INT(m_Fake.rows, rows);
    M_FrameDelay(guest);
    CHECK_EQ_INT(m_Fake.now, M_FrameEnd(2));
    M_CallDelay(guest, 50);
    CHECK_EQ_INT(m_Fake.now, M_FrameEnd(5));
    CHECK_EQ_INT(m_Fake.rows, rows + 3);
    CHECK(!m_Fake.quit);
    CHECK_EQ_INT(guest->on_shutdown(guest->context, 0), 2);
}

TEST(back_to_back_delays_leave_the_work_between_them_out)
{
    const DOSBOX_GUEST *const guest = M_Start("dosbox_chain", "frames 100\n");
    M_FrameDelay(guest);
    M_FrameDelay(guest);
    M_CallDelay(guest, 40);
    const uint64_t first = M_FrameEnd(1) + 40000;
    CHECK_EQ_INT(m_Fake.now, first);
    m_Fake.now += 5000;
    M_CallDelay(guest, 40);
    CHECK_EQ_INT(m_Fake.now, first + 40000);
    M_FrameDelay(guest);
    const uint64_t waited = m_Fake.now;
    m_Fake.now += 5000;
    M_CallDelay(guest, 10);
    CHECK_EQ_INT(m_Fake.now, waited + 15000);
    CHECK_EQ_INT(guest->on_shutdown(guest->context, 0), 2);
}

TEST(polls_end_one_frame_each_and_other_sites_none)
{
    const DOSBOX_GUEST *const guest = M_Start("dosbox_poll", "frames 100\n");
    M_FrameDelay(guest);
    CHECK_EQ_INT(m_Fake.now, 0);
    m_Fake.regs.flags = 0;
    M_Arrive(guest, M_SITE_POLL);
    M_Arrive(guest, M_SITE_POLL);
    M_Arrive(guest, M_SITE_POLL);
    CHECK_EQ_INT(m_Fake.now, M_FrameEnd(1));
    m_Fake.regs.flags = M_FLAG_ZERO;
    M_Arrive(guest, M_SITE_POLL);
    M_Arrive(guest, M_SITE_VBLANK_END);
    M_Arrive(guest, M_SITE_CALL);
    CHECK_EQ_INT(m_Fake.now, M_FrameEnd(1));
    CHECK_EQ_INT(m_Fake.calls, 1);
    CHECK_EQ_INT(guest->on_shutdown(guest->context, 0), 2);
}

TEST(a_poll_lets_its_jump_run_once_after_a_vsync_wait)
{
    const DOSBOX_GUEST *const guest =
        M_Start("dosbox_poll_start", "frames 100\n");
    M_FrameDelay(guest);
    m_Fake.regs.flags = 0;
    m_Fake.halted = false;
    guest->on_site(guest->context, M_LOAD + M_SITE_POLL);
    CHECK(!m_Fake.halted);
    guest->on_site(guest->context, M_LOAD + M_SITE_POLL);
    CHECK(m_Fake.halted);
    M_Arrive(guest, M_SITE_POLL);
    CHECK_EQ_INT(m_Fake.now, M_FrameEnd(0));
    M_FrameDelay(guest);
    M_FrameDelay(guest);
    const uint64_t now = m_Fake.now;
    m_Fake.regs.flags = 0;
    m_Fake.halted = false;
    guest->on_site(guest->context, M_LOAD + M_SITE_POLL);
    CHECK(!m_Fake.halted);
    CHECK_EQ_INT(m_Fake.now, now);
    CHECK_EQ_INT(guest->on_shutdown(guest->context, 0), 2);
}

TEST(a_wait_lets_a_pending_vsync_in_before_it_halts)
{
    const DOSBOX_GUEST *const guest = M_Start("dosbox_pending", "frames 100\n");
    M_FrameDelay(guest);
    m_Fake.pending = true;
    m_Fake.regs.flags = M_FLAG_CARRY;
    m_Fake.halted = false;
    guest->on_site(guest->context, M_LOAD + M_SITE_VSYNC);
    CHECK(!m_Fake.halted);
    CHECK_EQ_INT(m_Fake.now, 0);
    for (int32_t i = 0; i < 1000 && !m_Fake.halted; i++) {
        guest->on_site(guest->context, M_LOAD + M_SITE_VSYNC);
    }
    CHECK(m_Fake.halted);
    CHECK_EQ_INT(guest->on_shutdown(guest->context, 0), 2);
}

TEST(a_wait_lets_its_jump_run_once_after_the_vsync)
{
    const DOSBOX_GUEST *const guest = M_Start("dosbox_stale", "frames 100\n");
    M_FrameDelay(guest);
    CHECK_EQ_INT(m_Fake.count1, 1);
    const uint64_t now = m_Fake.now;
    m_Fake.regs.flags = M_FLAG_CARRY;
    m_Fake.halted = false;
    guest->on_site(guest->context, M_LOAD + M_SITE_VSYNC);
    CHECK(!m_Fake.halted);
    guest->on_site(guest->context, M_LOAD + M_SITE_VSYNC);
    CHECK(m_Fake.halted);
    CHECK_EQ_INT(m_Fake.now, now);
    CHECK_EQ_INT(guest->on_shutdown(guest->context, 0), 2);
}

TEST(a_vblank_end_wait_clears_the_vblank)
{
    const DOSBOX_GUEST *const guest = M_Start("dosbox_vblank", "frames 100\n");
    M_FrameDelay(guest);
    CHECK(m_Fake.vblank);
    m_Fake.regs.flags = 0;
    M_Arrive(guest, M_SITE_VBLANK_END);
    CHECK(!m_Fake.vblank);
    CHECK_EQ_INT(guest->on_shutdown(guest->context, 0), 2);
}

TEST(sites_follow_the_running_program)
{
    const DOSBOX_GUEST *const guest =
        M_Start("dosbox_exec", "frames 100\nstart level 7\n");
    CHECK_EQ_INT(m_Fake.execs, 1);
    CHECK_EQ_INT(m_Fake.start, 7);
    CHECK_EQ_INT(m_Fake.sites, (int32_t)ARRAY_SIZE(m_Sites));
    CHECK_EQ_INT(m_Fake.timer, DOSBOX_WATCHDOG_TICK);
    CHECK_EQ_INT(Dosbox_Program(), 0);
    CHECK_EQ_INT(Dosbox_LoadSegment(), M_PSP + 0x10);
    guest->on_exec(guest->context, "OTHER.EXE", 0x2000);
    CHECK_EQ_INT(Dosbox_Program(), 0);
    CHECK_EQ_INT(m_Fake.execs, 1);
    guest->on_exec(guest->context, "FAKE.COM", M_PSP);
    CHECK_EQ_INT(m_Fake.execs, 2);
    CHECK_EQ_INT(Dosbox_Program(), 0);
    CHECK_EQ_INT(m_Fake.sites, (int32_t)ARRAY_SIZE(m_Sites));
    guest->on_exit(guest->context, M_PSP, 0);
    CHECK_EQ_INT(m_Fake.sites, 0);
    CHECK_EQ_INT(Dosbox_Program(), -1);
    CHECK_EQ_INT(guest->on_shutdown(guest->context, 0), 2);
}

TEST(the_watchdog_fails_a_run_with_no_site)
{
    const DOSBOX_GUEST *const guest =
        M_Start("dosbox_watchdog", "frames 100\n");
    M_FrameDelay(guest);
    m_Fake.regs.ip = 0x0123;
    const uint64_t start = m_Fake.now;
    while (!m_Fake.quit && m_Fake.now - start < 2 * DOSBOX_WATCHDOG) {
        m_Fake.now += m_Fake.timer;
        guest->on_timer(guest->context);
    }
    CHECK(m_Fake.quit);
    CHECK_EQ_INT(m_Fake.status, 2);
    CHECK(m_Fake.now - start >= DOSBOX_WATCHDOG);
    CHECK(m_Fake.now - start < DOSBOX_WATCHDOG + DOSBOX_WATCHDOG_TICK);
    CHECK_EQ_INT(guest->on_shutdown(guest->context, 0), 2);
}

#ifndef _WIN32
TEST(image_input_is_exposed_through_the_guest_drive)
{
    const DOSBOX_GUEST *const guest =
        M_StartWithData("dosbox_image", "frames 4\ninput 0 none\n", true);
    CHECK(m_Fake.image_mounted);
    for (size_t i = 0; !m_Fake.quit && i < 16; i++) {
        M_FrameDelay(guest);
    }
    CHECK(m_Fake.quit);
    CHECK_EQ_INT(guest->on_shutdown(guest->context, 0), 0);
}
#endif
