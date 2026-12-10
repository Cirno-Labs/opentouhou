#pragma once

// The palette fades of th05: they step the tone toward black or white on
// the game's wait, which counts the IRQ or the GDC edges, instead of
// pc98/zun/palette's vertical syncs.

#include "th05/wait.h"

#include "pc98/zun/palette.h"

typedef struct {
    int16_t speed;
    int16_t target;
    int16_t delta;
    int16_t tone;
    uint16_t remaining;
    WAIT wait;
    bool shown;
    bool active;
} FADE;

// Starts a fade with an initial IRQ-counter or GDC-edge wait.
void Fade_Begin(FADE *fade, PALETTE_FADE_KIND kind, int16_t speed);

// Resumes admitted waits and shows 18 palettes, six tones apart. Keeps a
// local tone independent of other palette writes. Nonpositive speed finishes
// after the initial alignment wait. Returns true when finished.
bool Fade_Update(FADE *fade);
