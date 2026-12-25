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
// draw priority 3. Left and right pick the shot, up and down the
// difficulty, confirm steps through the pages, the high scores and then
// ten spell cards a page, and cancel returns to the title menu. A spell
// card page names the cards met on any shot and counts the captures and
// attempts of the shot picked. On the spell record of Extra's third
// shot, typing IDONTDRINKBEERTOENDING on the keyboard opens every practice
// stage.
extern const SCENE_STRATEGY g_SceneScores;

// Runs the score entry at calc priority 1 and draw priority 46. Copies the
// high score lists and the last name of th10/progress as it begins, and
// saves them through Progress_SaveHighScoreLists as it ends. A practice
// keeps its best score and names none; any other run enters its score into
// the list of its shot and difficulty with the date of th10/saves. A score
// that reaches the list takes a name of up to eight characters on the grid
// from the 11th calc on; the name typed becomes the last name. Then
// notifies SCENE_EVENT_RESUME_GAME. Over the title after the ending, it
// runs as the title's MENU_SCREEN_NAME_ENTRY, by SCORES_NAME_PHASE: its
// music and pages, input from the 9th calc on, and 6 calcs to close, after
// which it leaves the title at MENU_SCREEN_REPLAY_SAVE and notifies
// SCENE_EVENT_DONE.
extern const SCENE_STRATEGY g_SceneScoreEntry;

// Runs the replay save at calc priority 1 and draw priority 46, over the
// game over or, after the score entry that follows a clear, over the
// title. Lists the numbered replay slots of th10/saves: up and down move
// the cursor, ok opens the name and cancel closes the list. The name starts
// from the last name of th10/progress and takes up to eight characters on
// the grid. Back and cancel remove the last character; cancel on an empty
// name returns to the list. End saves the run's replay into the slot, as
// the name typed and the date of th10/saves, makes the name the last name
// and returns to the list. The slowdown, which is not measured, is 0.
//
// Over the game over, the list and the name each take input from their
// 11th calc. Over the title, the list takes input from its 8th calc as it
// opens and at once after that, the name at once, and the replay is saved
// as a cleared run. Closing over the title takes 6 calcs, drops the
// recording, starts the title music and opens the title menu.
extern const SCENE_STRATEGY g_SceneReplaySave;
