#pragma once

#include <stdint.h>

// Draws the music room's keyboard on the drawing page: one row of eight
// octaves for each of FM parts 1 to 5 and one that SSG parts 1 and 2
// share, labelled at its left, with the key of each playing note pressed.
// Writes the colors through the original's GRCG patterns, which leave each
// white key's right edge pixel alone.

#define PIANO_PARTS 7

// Forgets the notes drawn so far, as a fresh OP process does.
void Piano_Reset(void);

// Draws the six empty keyboards and their labels.
void Piano_DrawAll(void);

// Takes FM parts 1 to 5, then SSG parts 1 and 2, with 0xff for a part at
// rest. Redraws each FM keyboard whose note changed in this call or the
// one before, so that both pages catch up, and the SSG keyboard always.
// Draws nothing for a note outside the eight octaves.
void Piano_Update(const uint8_t notes[PIANO_PARTS]);
