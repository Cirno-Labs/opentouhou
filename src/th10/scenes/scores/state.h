#pragma once

#include "th10/anm.h"
#include "th10/progress.h"
#include "th10/scene.h"

#include <stdint.h>

// Runs the calcs of the player data screen, pushed over the title, and of
// the score entry and the replay save, pushed over the game over or the
// title.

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

// Names the phases of the name entry over the title after the ending,
// kept in g_Menu's phase, as the original's.
typedef enum {
    SCORES_NAME_OPEN = 0,
    SCORES_NAME_WAIT = 1,
    SCORES_NAME_EDIT = 2,
    SCORES_NAME_LEAVE = 3,
} SCORES_NAME_PHASE;

// Names the phases of the replay save over the title, kept in g_Menu's
// phase, as the original's.
typedef enum {
    SCORES_SAVE_PHASE_OPEN = 0,
    SCORES_SAVE_PHASE_WAIT = 1,
    SCORES_SAVE_PHASE_SLOTS = 2,
    SCORES_SAVE_PHASE_NAME = 3,
    SCORES_SAVE_PHASE_LEAVE = 4,
} SCORES_SAVE_PHASE;

// Names the steps of the replay save.
typedef enum {
    SCORES_SAVE_SLOTS, // the cursor picks one of the numbered slots
    SCORES_SAVE_NAME, // the name of the replay is typed on the grid
    SCORES_SAVE_LEAVE, // the screen over the title closes
} SCORES_SAVE_STEP;

// Holds a cursor that wraps around count entries.
typedef struct {
    int32_t selection;
    int32_t count;
} SCORES_WRAP;

// Holds the board of the three scenes.
typedef struct {
    // The player data screen's difficulty and page: page 0 holds the high
    // scores, each other ten spell cards.
    SCORES_WRAP difficulty;
    SCORES_WRAP page;
    ANM_ID ascii_frame;
    ANM_ID lines[SCORES_CARDS_PER_PAGE];
    // The score entry and the replay save: a copy of every high score
    // list, with the run's score entered, and the name typed for the score
    // or for the replay.
    int32_t frames; // since the entry or the step began, up to its wait
    int32_t entry; // the run's entry in run_list, or -1
    uint8_t name[HIGH_SCORE_NAME_BYTES]; // padded with spaces
    int32_t length; // of the name without the padding
    int32_t cell; // the cursor's cell on the grid
    HIGH_SCORE_LIST lists[DIFFICULTY_COUNT][SCORE_SHOT_SLOT_COUNT];
    HIGH_SCORE *run_list; // the list of the run's shot and difficulty
    LAST_NAME last_name;
    SCORES_SAVE_STEP save_step;
    int32_t wait; // the calcs that the step waits before it takes input
    // The name entry and the replay save opened over the title after a
    // clear.
    bool over_title;
    SCORES_WRAP slot; // the numbered replay slot under the cursor
    uint32_t date; // seconds since 1970, as the slot was chosen
} SCORES_BOARD;

extern const SCORES_BOARD *const g_ScoresBoard;

// Holds the cells of the name entry grid by row: the characters, then
// space, back and end.
extern const char g_ScoresNameGrid[SCORES_CELL_COUNT + 1];

// Runs the player data screen at calc priority 6 and draws its rows at
// draw priority 3: the high scores and the spell cards of each shot and
// difficulty. Cancel returns to the title menu.
extern const SCENE_STRATEGY g_SceneScores;

// Returns whether the run's score enters the high score list of its shot
// and difficulty, by the rule the score entry enters it with.
bool Scores_ReachesEntry(void);

// Runs the score entry at calc priority 1 and draw priority 46.
extern const SCENE_STRATEGY g_SceneScoreEntry;

// Runs the replay save at calc priority 1 and draw priority 46, over the
// game over or, after the score entry that follows a clear, over the
// title.
extern const SCENE_STRATEGY g_SceneReplaySave;
