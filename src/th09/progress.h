#pragma once

#include "th09/saves.h"

#include <stdint.h>

// Holds the records of score.dat (th09/saves) while the game runs and
// applies the game's rules to them: the high scores, the last name, the
// clears, the characters open and the play statistics.

// Holds the records of score.dat.
typedef struct {
    HIGH_SCORE_LIST high_scores[SCORE_DIFFICULTY_COUNT][SCORE_CHARACTER_COUNT];
    LAST_NAME last_name;
    PLAY_STATS play_stats;
} PROGRESS;

extern const PROGRESS *const g_Progress;

// Empties the progress and stops the played time.
void Progress_Reset(void);

// Loads the high scores, the last name and the play statistics of
// score.dat, as the game does when it starts. Play statistics that the
// file lacks start with the first piece of music heard and the first five
// characters open in matches and in the story.
void Progress_Load(void);

// Saves score.dat from the progress, after adding the run time as
// Progress_AddRunTime does. Draws the order of the chunks, the file's key
// and its random byte from the gameplay RNG.
void Progress_Save(void);

// Inserts entry into the high score list of its character and difficulty
// as Saves_InsertHighScore does, and returns its place.
int32_t Progress_InsertHighScore(const HIGH_SCORE *entry);

// Counts a story clear of character on difficulty, up to 999999.
void Progress_CountClear(int32_t character, int32_t difficulty);

// Counts a story match against character, up to 999999.
void Progress_CountMatchMet(int32_t character);

// Returns whether character has a story clear on any difficulty.
bool Progress_HasCleared(int32_t character);

// Returns the story clears of character on difficulty, or, for a
// negative difficulty, the counts of Easy to Lunatic or'ed together.
// PLAY_STATS_MATCHES_MET returns the story matches against character.
int32_t Progress_GetClears(int32_t character, int32_t difficulty);

// Open character to play against in a match, in the story and in the
// Extra story.
void Progress_OpenVersus(int32_t character);
void Progress_OpenStory(int32_t character);
void Progress_OpenExtra(int32_t character);

// Marks piece of music bgm heard, for the music room.
void Progress_MarkBgmHeard(int32_t bgm);

// Adds the wall clock time since the program's start, or since the last
// call, to the run time. A wall clock that went backward adds nothing.
void Progress_AddRunTime(void);

// Starts measuring the played time from now, without adding.
void Progress_StartPlayTime(void);

// Adds the time since the played time last started or added to the
// played time. A wall clock that went backward measures from its start.
void Progress_AddPlayTime(void);

// Sets the eight-byte CP932 name of a high score entry, followed by NUL.
void Progress_SetHighScoreName(
    int32_t character, int32_t difficulty, int32_t rank, const uint8_t name[9]);

// Sets the last entered name, eight CP932 bytes followed by NUL.
void Progress_SetLastName(const uint8_t name[9]);
