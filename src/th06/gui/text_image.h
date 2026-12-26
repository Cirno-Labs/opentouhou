#pragma once

#include <stdint.h>

// Loads the pre-drawn text rows that the game's files have, ti_*.png: the
// stage title or logo, the song titles and the boss titles and names. A bad or
// missing image replaces nothing.
void Gui_LoadTextImages(void);

// Gives the text sprites their own rows and scripts back, and releases
// the images.
void Gui_FreeTextImages(void);

// Shows the rows of stage on the text sprites: the stage title, the
// stage's song, the boss title and the boss name.
void Gui_ShowStageImages(int32_t stage);

// Shows the row of the boss song of stage on the song title sprite.
void Gui_ShowBossSongImage(int32_t stage);

// Returns whether a text image replaces sprite, so that no text is drawn
// into its row.
bool Gui_TextImageReplaces(int32_t sprite);

// Returns whether the stage logo image replaces the stage title.
bool Gui_ShowsStageLogo(void);
