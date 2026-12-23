#pragma once

// Draws the text of the player data screen, the score entry and the replay
// save: the high scores, the play counts, the run's list, the replay slots
// and the name grid.

// Draws the high scores of the board of th10/scenes/scores/state.h on the
// first page and the play counts on every page, as the player data
// screen's draw priority runs.
void Scores_Draw(void);

// Draws the run's list under its header, with the name over the run's
// entry and the grid below the play area's middle, as the score entry's
// draw priority runs.
void Scores_DrawEntry(void);

// Draws the replay slots with the cursor's row highlighted, or, while the
// name is typed, the slot's row with the run, sliding to the middle over
// ten calcs, with the name and the grid, as the replay save's draw
// priority runs. Over the title, the rows take the replay menu's layout.
void Scores_DrawReplaySave(void);
