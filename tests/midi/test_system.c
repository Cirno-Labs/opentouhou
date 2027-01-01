#include "tests/test.h"
#include "tests/test_allocator.h"

#include "midi/system.h"
#include "midi/system_backend.h"

#include <math.h>

// Stands in for a platform's MIDI out: its clock is m_Now, and it keeps the
// stamp of the last message.
struct MIDI_SYSTEM_BACKEND {
    int32_t unused;
};

static MIDI_SYSTEM_BACKEND m_Backend;
static double m_Now;
static double m_LastAt;
static int32_t m_Sent;

RESULT MidiSystemBackend_Open(
    const char *, const ALLOCATOR *, MIDI_SYSTEM_BACKEND **const out)
{
    *out = &m_Backend;
    return OK;
}

double MidiSystemBackend_GetTime(MIDI_SYSTEM_BACKEND *)
{
    return m_Now;
}

void MidiSystemBackend_Send(
    MIDI_SYSTEM_BACKEND *, const uint8_t *, uint32_t, const double at)
{
    m_LastAt = at;
    m_Sent++;
}

void MidiSystemBackend_Close(MIDI_SYSTEM_BACKEND *)
{
}

// Is the lead of a message after the clocks line up: one mix block.
#define M_LEAD (1024.0 / 48000.0)

static bool M_IsAt(const double expected)
{
    return fabs(m_LastAt - expected) < 1e-9;
}

static void M_Send(MIDI_SYSTEM *const system)
{
    const uint8_t note_on[] = { 0x90, 60, 100 };
    MidiSystem_Send(system, note_on, sizeof(note_on));
}

TEST(stamps_messages_by_the_frames_rendered)
{
    TEST_ALLOCATOR allocator;
    TestAllocator_Init(&allocator);
    MIDI_SYSTEM *system = nullptr;
    CHECK(Result_Log(
        MidiSystem_Open("", &allocator.allocator, &system), LOG_LEVEL_ERROR));
    m_Now = 10.0;
    M_Send(system);
    CHECK(M_IsAt(10.0 + M_LEAD));

    // The render runs ahead of the clock, and the stamps follow the frames.
    MidiSystem_Advance(system, 4800);
    M_Send(system);
    CHECK(M_IsAt(10.1 + M_LEAD));
    m_Now = 10.05;
    MidiSystem_Advance(system, 4800);
    M_Send(system);
    CHECK(M_IsAt(10.2 + M_LEAD));

    // A stamp that falls behind the clock lines the clocks up again.
    m_Now = 11.0;
    M_Send(system);
    CHECK(M_IsAt(11.0 + M_LEAD));
    MidiSystem_Advance(system, 480);
    M_Send(system);
    CHECK(M_IsAt(11.01 + M_LEAD));

    // So does one too far ahead of it.
    MidiSystem_Advance(system, 48000);
    M_Send(system);
    CHECK(M_IsAt(11.0 + M_LEAD));
    CHECK_EQ_INT(m_Sent, 6);
    MidiSystem_Close(system);
    CHECK_EQ_INT(allocator.live_blocks, 0);
}
