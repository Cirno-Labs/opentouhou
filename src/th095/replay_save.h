#pragma once

#include <stdint.h>

// Runs the save replay screens that the failed and cleared menus open: the
// picker of the numbered slots, then the name entry, whose end key saves
// the scene's recording to the slot picked and goes back to the picker.

// Opens the slot picker with the cursor on the first slot, and the name
// entry's cursors on the first character and the first key. date, seconds
// since 1970, is what the replay saves and the name entry shows.
void ReplaySave_Open(uint32_t date);

// Steps the screens. Returns false once cancel leaves the slot picker.
bool ReplaySave_Update(void);

// Draws the screen that shows.
void ReplaySave_Draw(void);
