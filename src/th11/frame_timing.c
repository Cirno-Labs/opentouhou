#include "th11/frame_timing.h"

#include <string.h>

static FRAME_TIMING m_Timing;
const FRAME_TIMING *const g_FrameTiming = &m_Timing;

static const FRAME_TIMING_GAME *m_Game;
static uint64_t m_HostOrigin;
static uint64_t m_Origin;
static bool m_HasOrigin;

void FrameTiming_Reset(void)
{
    const double clock_seconds = m_Timing.clock_seconds;
    memset(&m_Timing, 0, sizeof(m_Timing));
    m_Timing.clock_seconds = clock_seconds;
    m_Game = nullptr;
}

void FrameTiming_LatchClock(
    const uint64_t frame_microseconds, const uint64_t origin_microseconds)
{
    if (!m_HasOrigin || origin_microseconds != m_HostOrigin) {
        m_HostOrigin = origin_microseconds;
        m_Origin = origin_microseconds;
        m_HasOrigin = true;
    }
    if (frame_microseconds < m_Origin) {
        m_Origin = frame_microseconds;
    }
    m_Timing.clock_seconds =
        (double)(frame_microseconds - m_Origin) / 1000000.0;
}

RESULT FrameTiming_SetGame(const FRAME_TIMING_GAME *const game)
{
    FAIL_IF(
        game != nullptr
            && (game->flags == nullptr || game->clear_flags == nullptr),
        "Frame timing requires live gameplay flags and their mutator");
    m_Game = game;
    if (game != nullptr) {
        m_Timing.elapsed = 0;
        m_Timing.limit = 0;
    }
    return OK;
}

void FrameTiming_Update(const uint32_t frames)
{
    if (m_Timing.clock_seconds < m_Timing.sample_time) {
        m_Timing.sample_time = m_Timing.clock_seconds;
    }
    const double delta = m_Timing.clock_seconds - m_Timing.sample_time;
    if (delta >= 1.0) {
        m_Timing.sample_time += delta;
        m_Timing.fps = (float)((double)m_Timing.frames / delta);
        if (m_Timing.fps > 65.0f) {
            // Preserve the native signed counter's bit pattern on overflow.
            uint32_t fast_windows = (uint32_t)m_Timing.fast_windows + 1u;
            memcpy(&m_Timing.fast_windows, &fast_windows, sizeof(fast_windows));
        } else {
            m_Timing.fast_windows = 0;
        }
        if (m_Game != nullptr) {
            if ((*m_Game->flags & 0x14) == 0) {
                m_Timing.limit += 60.0;
                m_Timing.elapsed +=
                    m_Timing.fps > 57.0 ? 60.0 : (double)m_Timing.fps;
            }
            m_Game->clear_flags(0x80);
        }
        m_Timing.frames = 0;
    }
    m_Timing.frames += frames;
}
