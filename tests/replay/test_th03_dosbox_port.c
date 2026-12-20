#include "replay/dosbox/dosbox.h"
#include "tests/test.h"

#include <string.h>

const uint8_t g_Th03Launcher[] = { 0 };
const size_t g_Th03LauncherSize = sizeof(g_Th03Launcher);

static const DOSBOX_PORT *m_Port;
static uint8_t m_Memory[0x100000];
static DOSBOX_REGS m_Regs;
static size_t m_Writes;
static uint32_t m_Observed;
static uint32_t m_Removed;
static size_t m_Pins;
static bool m_Pinned;
static uint64_t m_Now;
static uint64_t m_ClockSamples[2];
static const uint16_t m_TimerSetup[] = { 0x2400, 0x2500, 0x2600, 0x263f };

const DOSBOX_GUEST *Dosbox_Attach(
    const DOSBOX_HOST *host, int argc, char **argv);

const DOSBOX_GUEST *Dosbox_Start(
    const DOSBOX_PORT *const port, const DOSBOX_HOST *const host,
    const int argc, char **const argv)
{
    m_Port = port;
    return nullptr;
}

DOSBOX_REGS Dosbox_Regs(void)
{
    return m_Regs;
}

void Dosbox_Read(
    const uint16_t segment, const uint16_t offset, void *const out,
    const size_t size)
{
    memcpy(out, &m_Memory[segment * 16 + offset], size);
}

void Dosbox_Write(
    const uint16_t segment, const uint16_t offset, const void *const bytes,
    const size_t size)
{
    memcpy(&m_Memory[segment * 16 + offset], bytes, size);
    m_Writes++;
}

uint16_t Dosbox_LoadSegment(void)
{
    return 0x1000;
}

int32_t Dosbox_Program(void)
{
    return 0;
}

uint32_t Dosbox_Buttons(void)
{
    return 0;
}

const START_VALUE *Dosbox_Starts(size_t *const count)
{
    *count = 0;
    return nullptr;
}

const STAGED_FILE *Dosbox_Staged(size_t *const count)
{
    *count = 0;
    return nullptr;
}

void Dosbox_RecordClock(const uint32_t key, const uint64_t microseconds)
{
    m_ClockSamples[key] = microseconds;
}

bool Dosbox_IsClockPinned(void)
{
    return m_Pinned;
}

uint64_t Dosbox_Now(void)
{
    return m_Now;
}

void Dosbox_PinClock(void)
{
    m_Pins++;
}

void Dosbox_ObserveSite(const uint32_t address)
{
    m_Observed = address;
}

void Dosbox_RemoveObserver(const uint32_t address)
{
    m_Removed = address;
}

void Dosbox_RecordDate(const uint32_t date)
{
}

TEST(original_loader_returns_select_the_verified_backup_in_guest_memory)
{
    Dosbox_Attach(nullptr, 0, nullptr);
    const char *const names[] = {
        "op.EXE",
        "OP.EXE",
        "D:\\TOUHOU\\YUMEZIKU\\op.exe",
        "D:op.exe",
    };
    for (uint8_t id = 22; id <= 23; id++) {
        const DOSBOX_SITE *const site = &m_Port->sites[id];
        CHECK_EQ_INT(site->kind, DOSBOX_SITE_CALL);
        CHECK_EQ_INT(site->program, id == 22 ? 1 : 2);
        CHECK_EQ_INT(site->segment, 0);
        CHECK_EQ_INT(site->offset, id == 22 ? 0x8c12 : 0x8d44);
        for (size_t i = 0; i < ARRAY_SIZE(names); i++) {
            memset(m_Memory, 0xa5, sizeof(m_Memory));
            memset(&m_Regs, 0, sizeof(m_Regs));
            m_Regs.ds = 0x2345;
            m_Regs.dx = 0x321;
            m_Regs.ax = 0x3d00;
            char *const path = (char *)&m_Memory[m_Regs.ds * 16 + m_Regs.dx];
            const size_t size = strlen(names[i]);
            memcpy(path, names[i], size + 1);
            m_Writes = 0;
            m_Port->on_site(nullptr, id);
            CHECK_EQ_INT(m_Writes, 1);
            CHECK_EQ_INT(memcmp(path, names[i], size - 3), 0);
            CHECK_EQ_STR(path + size - 3, "BAK");
            CHECK_EQ_INT((uint8_t)path[-1], 0xa5);
            CHECK_EQ_INT((uint8_t)path[size + 1], 0xa5);
            CHECK_EQ_INT(m_Regs.ax, 0x3d00);
        }
    }
}

TEST(other_program_requests_and_original_backup_names_are_preserved)
{
    Dosbox_Attach(nullptr, 0, nullptr);
    const char *const names[] = {
        "MAIN.EXE", "MAINL.EXE", "OP.BAK", "stop.exe", "op.com", "",
    };
    for (size_t i = 0; i < ARRAY_SIZE(names); i++) {
        memset(m_Memory, 0, sizeof(m_Memory));
        memset(&m_Regs, 0, sizeof(m_Regs));
        m_Regs.ds = 0x2345;
        m_Regs.dx = 0x321;
        m_Regs.ax = 0x3d00;
        char *const path = (char *)&m_Memory[m_Regs.ds * 16 + m_Regs.dx];
        memcpy(path, names[i], strlen(names[i]) + 1);
        m_Writes = 0;
        m_Port->on_site(nullptr, 23);
        CHECK_EQ_INT(m_Writes, 0);
        CHECK_EQ_STR(path, names[i]);
    }
}

TEST(clock_pinning_waits_for_the_pmd_timer_start_write)
{
    Dosbox_Attach(nullptr, 0, nullptr);
    m_Observed = 0;
    m_Removed = 0;
    m_Pins = 0;
    memset(&m_Regs, 0, sizeof(m_Regs));
    m_Port->on_load(nullptr, "OTHER.COM", 0x2000);
    CHECK_EQ_INT(m_Observed, 0);
    m_Port->on_load(nullptr, "PMD.COM", 0x2000);
    CHECK_EQ_INT(m_Observed, 0x23dee);

    m_Regs.dx = 0x18a;
    for (size_t i = 0; i < ARRAY_SIZE(m_TimerSetup); i++) {
        m_Regs.ax = m_TimerSetup[i];
        m_Port->observe_site(nullptr, m_Observed);
    }
    CHECK_EQ_INT(m_Pins, 0);
    m_Regs.ax = 0x273f;
    m_Regs.dx = 0x188;
    m_Port->observe_site(nullptr, m_Observed);
    CHECK_EQ_INT(m_Pins, 0);
    m_Regs.dx = 0x18a;
    m_Port->observe_site(nullptr, m_Observed + 1);
    CHECK_EQ_INT(m_Pins, 0);
    m_Port->observe_site(nullptr, m_Observed);
    CHECK_EQ_INT(m_Pins, 1);
    CHECK_EQ_INT(m_Removed, m_Observed);
}

TEST(frame_clock_samples_follow_the_explicit_clock_policy)
{
    Dosbox_Attach(nullptr, 0, nullptr);
    m_Pinned = false;
    m_Now = 123456;
    m_Port->port.seed(nullptr);
    m_Port->advance(nullptr);
    CHECK_EQ_INT(m_ClockSamples[0], 0);
    m_Port->advance(nullptr);
    CHECK_EQ_INT(m_ClockSamples[0], 16666);

    m_Pinned = true;
    m_Now = 0;
    m_Port->port.seed(nullptr);
    m_Port->advance(nullptr);
    CHECK_EQ_INT(m_ClockSamples[0], 0);
    m_Now = 17000;
    m_Port->advance(nullptr);
    CHECK_EQ_INT(m_ClockSamples[0], 17000);
    CHECK_EQ_INT(m_ClockSamples[1], 0);
}

TEST(keyboard_bindings_cover_both_players)
{
    Dosbox_Attach(nullptr, 0, nullptr);
    uint32_t covered = 0;
    for (size_t i = 0; i < m_Port->key_count; i++) {
        CHECK(m_Port->keys[i].code < DOSBOX_KEY_BITMAP_SIZE * 8);
        covered |= m_Port->keys[i].mask;
    }
    const HARNESS_GAME *const game = m_Port->port.game;
    for (size_t i = 0; i < game->binding_count; i++) {
        CHECK_EQ_INT(game->bindings[i].mask & covered, game->bindings[i].mask);
    }
}
