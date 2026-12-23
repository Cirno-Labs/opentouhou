#pragma once

// Draws the text of the player data screen and of the score entry: the
// high scores, the play counts, the run's list and the name grid.

// Draws the high scores of the board of th10/scenes/scores/state.h on the
// first page and the play counts on every page, as the player data
// screen's draw priority runs.
void Scores_Draw(void);

// Draws the run's list under its header, with the name over the run's
// entry and the grid below the play area's middle, as the score entry's
// draw priority runs.
void Scores_DrawEntry(void);
