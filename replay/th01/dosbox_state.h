#pragma once

#include "replay/th01/addresses.h"
#include "replay/th01/harness.h"

#include "pc98/vsync.h"

#include <stdint.h>

// Samples the original th01 under DOSBox for the replay harness, from the
// dosbox port's context and the emulated memory.

// Holds the dosbox port's context.
typedef struct {
    // Holds the virtual clock's VSync phase and the frames it began.
    VSYNC_CLOCK clock;
    uint32_t frames;
    // Holds the frame of the last OP menu call.
    uint32_t menu_frame;
    // Counts the music test's track starts since OP began.
    uint32_t track_starts;
    // Holds the segment of the resident block once found.
    uint16_t resident;
    // Holds the run's choices as OP's options held them last.
    uint32_t choices[4];
    // Tells whether REIIDEN has run, and whether the running one has set
    // its cards up.
    bool reiiden_ran;
    bool cards_set;
    // Holds the last cards' count and hash.
    uint32_t card_count;
    uint32_t card_hash;
} TH01_DOSBOX;

// Reads the resident block into out and returns whether it exists; then
// th01->resident gives its segment.
bool Th01Dosbox_Resident(TH01_DOSBOX *th01, RETAIL_RESIDENT *out);

// Samples the original's state at a VSync from emulated memory, one value
// per column of g_Th01Harness, as Th01Native_Sample does for the native
// game, from context, a TH01_DOSBOX.
void Th01Dosbox_Sample(void *context, uint32_t *row);
