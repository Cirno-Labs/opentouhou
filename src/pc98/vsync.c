#include "pc98/vsync.h"

#include "core/base/assert.h"

#define M_VSYNC_RATE 105263
#define M_HOST_RATE 111936

bool VSync_Advance(VSYNC_CLOCK *const clock)
{
    ASSERT(clock->phase < M_HOST_RATE);
    clock->phase += M_VSYNC_RATE;
    if (clock->phase < M_HOST_RATE) {
        return false;
    }
    clock->phase -= M_HOST_RATE;
    return true;
}

void VSyncWait_Begin(VSYNC_WAIT *const wait, const uint64_t edges)
{
    wait->edge = edges;
}

bool VSyncWait_IsReady(const VSYNC_WAIT *const wait, const uint64_t edges)
{
    return wait->edge != edges;
}
