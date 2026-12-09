#pragma once

// Holds the state that the opening, the battle and the ending (MAINL)
// pass to each other.
// Character ID zero is unselected; IDs 1..18 pair two palette banks.

#include "th03/settings.h"

#include "core/base/result.h"

// Raised on the first tick, after the startup assets load; data is the
// SESSION, which a subscriber may change.
#define PROGRAM_EVENT_START "program/start"

typedef enum {
    CHARACTER_REIMU,
    CHARACTER_MIMA,
    CHARACTER_MARISA,
    CHARACTER_ELLEN,
    CHARACTER_KOTOHIME,
    CHARACTER_KANA,
    CHARACTER_RIKAKO,
    CHARACTER_CHIYURI,
    CHARACTER_YUMEMI,
    CHARACTER_COUNT,
} CHARACTER;

// Names the stages, as session.stage holds them. Story mode fights six
// random opponents, the decisive battle in STAGE_7, then Chiyuri and
// Yumemi. A cleared story ends with STAGE_CLEAR, which high scores
// keep; STAGE_NONE marks a score screen opened only to view the scores.
typedef enum {
    STAGE_1 = 0,
    STAGE_2 = 1,
    STAGE_3 = 2,
    STAGE_4 = 3,
    STAGE_5 = 4,
    STAGE_6 = 5,
    STAGE_7 = 6,
    STAGE_8 = 7,
    STAGE_9 = 8,
    STAGE_ENDING = 9,
    STAGE_CLEAR = 99,
    STAGE_NONE = 255,
} STAGE_NUMBER;

typedef enum {
    SESSION_NONE = 0,
    SESSION_STORY = 1,
    SESSION_DEMO = 0x7f,
    SESSION_VERSUS_CPU = 0x80,
    SESSION_TWO_PLAYER = 0x81,
    SESSION_CPU_CPU = 0x82,
} SESSION_MODE;

typedef struct {
    SETTINGS options;
    uint8_t paletted[2];
    bool cpu[2];
    uint8_t scores[2][8];
    uint32_t seed;
    SESSION_MODE mode;
    uint8_t opponents[9];
    uint8_t opponent_tail;
    uint8_t winner;
    uint8_t stage;
    uint8_t lives;
    uint8_t credits;
    uint8_t skill;
    uint8_t demo;
    bool show_scores;
    bool fast_title;
    bool characters_unlocked;
    // The launcher logo has run; set at start, the program begins at the
    // opening.
    bool logo_shown;
} SESSION;

// The session, which only the Session_* verbs change.
extern const SESSION *const g_Session;

void Session_Init(const SETTINGS *settings);

// Raises PROGRAM_EVENT_START with the session.
void Session_Announce(void);

void Session_MarkLogoShown(void);

// Returns the CHARACTER, or -1 for a non-character ID.
int32_t Session_GetCharacter(uint8_t paletted);

// Decrements player zero's skill for hits and Bomb use, including versus play.
void Session_ReduceSkill(uint8_t player);

void Session_BeginStory(void);

// Selects human/CPU, human/human or CPU/CPU with choice 0, 1 or 2.
RESULT Session_BeginVersus(uint8_t choice);

// Chooses the story route with a local LCG, keeping the session seed.
RESULT Session_ChooseOpponents(void);

void Session_BeginDemo(void);

// Makes the next story opponent player one after the stage advances;
// returns false outside story mode or after player zero loses.
bool Session_ChooseNextOpponent(void);

void Session_Reseed(uint32_t seed);
void Session_AdvanceSeed(void);

// Gives a player a character ID.
void Session_SelectCharacter(uint8_t player, uint8_t paletted);

// Gives both players character ID 1 before a versus character select.
void Session_ResetCharacters(void);

// Moves a player's character ID to the other palette bank of the same
// character; palette is the bank the ID is in now.
void Session_SwitchPalette(uint8_t player, uint8_t palette);

// Flips fast_title and returns its previous value, so the title
// alternates between its full and its fast entrance.
bool Session_FlipFastTitle(void);

void Session_SetWinner(uint8_t winner);
void Session_AddLife(void);
void Session_LoseLife(void);
void Session_UseCredit(void);

// Steps back one stage and restores two lives to replay it after a
// continue.
void Session_Continue(void);

// Cycles the difficulty by delta through its four values.
void Session_ChangeDifficulty(int8_t delta);

// Switches music between on and off.
void Session_ToggleMusic(void);

// Marks whether the scores screen only shows the table; a view sets stage
// 255, which no run reaches.
void Session_MarkScoresView(bool view);

// Makes Chiyuri and Yumemi selectable.
void Session_UnlockCharacters(void);

// Keeps a player's eight score digits and clears the other player's.
void Session_StoreScore(uint8_t player, const uint8_t digits[8]);

// Clears both players' kept scores.
void Session_ClearScores(void);

void Session_AdvanceStage(void);

// Marks the story as finished by setting stage 99.
void Session_FinishStory(void);

// Leaves a versus mode for no mode; other modes stay.
void Session_CancelVersus(void);
