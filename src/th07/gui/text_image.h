#pragma once

#include <stdint.h>

// Loads the nameplate text images (the speaker's name and their
// title) that the game's files have, ti_*.png.
void Gui_LoadTextImages(void);
void Gui_FreeTextImages(void);

// Selects the row of a stage's nameplate text images and shows them in
// place of a live-rendered name or title.
void Gui_ShowStageImages(int32_t stage);

// Returns whether a text image currently replaces sprite.
bool Gui_TextImageReplaces(int32_t sprite);
