#include "replay/dosbox/dosbox.h"
#include "tests/test.h"

#include <string.h>

const uint8_t g_Th03Launcher[] = { 0 };
const size_t g_Th03LauncherSize = sizeof(g_Th03Launcher);

static const DOSBOX_PORT *m_Port;
static uint8_t m_Memory[0x100000];
static DOSBOX_REGS m_Regs;
static size_t m_Writes;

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
