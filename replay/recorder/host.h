#pragma once

// Gives the recorders the null host with a tick rate of their own: full
// speed every half second of ticks, so that a saved replay shows no
// slowdown.

// Selects the recorders' host.
void RecorderHost_Use(void);

// Restarts the tick rate that the host reports, as a fresh run starts.
void RecorderHost_ResetClock(void);
