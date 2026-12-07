// Gives a recorder the null host with a tick rate of its own.

#include "core/host.h"

#include "replay/bot/recorder.h"

#include "core/host/null.h"

static HOST m_Host;
static int32_t m_TickRateCalls;

// Reports full speed every half second of ticks, so that the saved replay
// shows no slowdown.
static bool M_GetTickRate(float *const out)
{
    m_TickRateCalls++;
    if (m_TickRateCalls < HOST_TICK_RATE / 2) {
        return false;
    }
    m_TickRateCalls = 0;
    *out = (float)HOST_TICK_RATE;
    return true;
}

void Recorder_UseHost(void)
{
    m_Host = g_NullHost;
    m_Host.get_tick_rate = M_GetTickRate;
    Host_Use(&m_Host);
}

void Recorder_ResetClock(void)
{
    m_TickRateCalls = 0;
}
