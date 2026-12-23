#pragma once

#include "th10/anm.h"
#include "th10/progress.h"
#include "th10/scene.h"

#include <stdint.h>

// Runs the calcs of the player data screen, pushed over the title, and of
// the score entry, pushed over the game over.

#define SCORES_CARDS_PER_PAGE 10
#define SCORES_NAME_LENGTH 8
#define SCORES_GRID_COLUMNS 13
#define SCORES_CELL_COUNT 91
#define SCORES_SPACE_CELL (SCORES_CELL_COUNT - 3)
#define SCORES_BACK_CELL (SCORES_CELL_COUNT - 2)
#define SCORES_END_CELL (SCORES_CELL_COUNT - 1)

// Names the phases of the player data screen, kept in g_Menu's phase.
typedef enum {
    SCORES_PHASE_ENTER = 0,
    SCORES_PHASE_OPEN = 1,
    SCORES_PHASE_BROWSE = 2,
    SCORES_PHASE_LEAVE = 3,
} SCORES_PHASE;

// Holds a cursor that wraps around count entries.
typedef struct {
    int32_t selection;
    int32_t count;
} SCORES_WRAP;

// Holds the board of both scenes.
typedef struct {
    // The player data screen's difficulty and page: page 0 holds the high
    // scores, each other ten spell cards.
    SCORES_WRAP difficulty;
    SCORES_WRAP page;
    ANM_ID ascii_frame;
    ANM_ID lines[SCORES_CARDS_PER_PAGE];
    // The score entry: a copy of every high score list, with the run's
    // score entered, and the name typed for it.
    int32_t frames; // since the entry began, up to its wait
    int32_t entry; // the run's entry in run_list, or -1
    uint8_t name[HIGH_SCORE_NAME_BYTES]; // padded with spaces
    int32_t length; // of the name without the padding
    int32_t cell; // the cursor's cell on the grid
    HIGH_SCORE_LIST lists[DIFFICULTY_COUNT][SCORE_SHOT_SLOT_COUNT];
    HIGH_SCORE *run_list; // the list of the run's shot and difficulty
    LAST_NAME last_name;
} SCORES_BOARD;

extern const SCORES_BOARD *const g_ScoresBoard;

// Holds the cells of the name entry grid by row: the characters, then
// space, back and end.
extern const char g_ScoresNameGrid[SCORES_CELL_COUNT + 1];

// Runs the player data screen at calc priority 6 and draws its rows at
// draw priority 3. Left and right pick the shot, up and down the
// difficulty, confirm steps through the pages, the high scores and then
// ten spell cards a page, and cancel returns to the title menu. A spell
// card page names the cards met on any shot and counts the captures and
// attempts of the shot picked. The keyboard sequence that opens every
// stage is not ported.
extern const SCENE_STRATEGY g_SceneScores;

// Runs the score entry at calc priority 1 and draw priority 46. Copies the
// high score lists and the last name of th10/progress as it begins, and
// saves them through Progress_SaveHighScoreLists as it ends. A practice
// keeps its best score and names none; any other run enters its score into
// the list of its shot and difficulty with the date of th10/saves. A score
// that reaches the list takes a name of up to eight characters on the grid
// from the 11th calc on; the name typed becomes the last name. Then
// notifies SCENE_EVENT_RESUME_GAME over the game over, or SCENE_EVENT_DONE
// when it replaced the ending.
extern const SCENE_STRATEGY g_SceneScoreEntry;
