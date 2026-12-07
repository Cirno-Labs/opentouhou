#pragma once

// VSync counters, and the waits that span frames built on them: a number
// of VSyncs, the next VSync, a key, a palette fade or a song measure,
// checked each frame until they end.

#include "pc98/vsync.h"
#include "pc98/zun/palette.h"

typedef struct {
    uint16_t count1;
    uint16_t count2;
    uint64_t edges;
} VSYNC_COUNTERS;

extern const VSYNC_COUNTERS *const g_WaitVSync;

typedef enum {
    WAIT_READY,
    WAIT_DELAY,
    WAIT_COUNTER,
    WAIT_KEY,
    WAIT_FADE,
    WAIT_MEASURE,
} WAIT_KIND;

typedef enum {
    WAIT_KEY_RELEASE,
    WAIT_KEY_PRESS,
    WAIT_KEY_DONE,
} WAIT_KEY_PHASE;

typedef struct {
    WAIT_KIND kind;
    uint16_t frames;
    // count1 when a counter or fade wait last looked.
    uint16_t count;
    uint16_t measure;
    WAIT_KEY_PHASE key_phase;
    uint8_t key_frames_left;
    bool key_pending;
    PALETTE_FADE fade;
    uint8_t key_frames;
    bool music;
} WAIT;

// The original's VSync interrupt handler's counters, cleared with the
// application or the program; edges is a serial of display edges that
// only the application clears, as it does the host phase.
void Wait_BeginApplication(void);

// Clears the program's counters, keeping the edge serial and host phase.
void Wait_BeginProgram(void);

// Reports a due VSync without counting it, so hooks sample the state first.
bool Wait_HostTick(void);

// Restarts count1, the VSyncs that the stage's frame has waited.
void Wait_ResetFrame(void);
void Wait_VSync(void);

// Returns count1, the VSyncs since the last Wait_ResetFrame.
uint16_t Wait_Frames(void);

// Captures the current edge serial.
void Wait_BeginEdge(VSYNC_WAIT *wait);

// Reports whether a VSync has come since Wait_BeginEdge, whatever the
// counters hold.
bool Wait_EdgeReady(const VSYNC_WAIT *wait);

// Clears the pending wait, leaving both interrupt counters.
void Wait_Cancel(WAIT *wait);

// Waits frames VSyncs; clears count1 even for zero frames.
void Wait_Delay(WAIT *wait, uint16_t frames);

// Waits for count1 to change, without clearing it.
void Wait_Edge(WAIT *wait);

// Waits for a key release, then a press, sampling every second VSync;
// key is whether the wait key is held now.
void Wait_Key(WAIT *wait, bool key);

// Starts the same key wait stepped by Wait_StepKey instead, without
// touching the VSync counters.
void Wait_KeyFrames(WAIT *wait, bool key);

// Steps a Wait_KeyFrames wait by one frame; returns true once it ends.
bool Wait_StepKey(WAIT *wait, bool key);

// Waits for a palette fade, advanced when count1 changes.
void Wait_Fade(WAIT *wait, PALETTE_FADE_KIND kind, int16_t speed);

// Waits for the music to reach measure, or fallback_frames without music.
void Wait_Measure(
    WAIT *wait, uint16_t measure, bool music, uint16_t fallback_frames);

// Reports whether the wait is over; a zeroed wait is.
bool Wait_Ready(WAIT *wait);

// Reports whether a key wait is over, as Wait_Ready does for the other
// kinds; key is whether the wait key is held now.
bool Wait_KeyReady(WAIT *wait, bool key);

// Reports whether a measure wait is over, as Wait_Ready does for the other
// kinds; measure is the song's current measure.
bool Wait_MeasureReady(WAIT *wait, uint16_t measure);
