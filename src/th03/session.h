#pragma once

// Holds the state that the opening, the battle and the ending (MAINL)
// pass to each other.
// Character ID zero is unselected; IDs 1..18 pair two palette banks.

#include "th03/settings.h"

#include "core/base/result.h"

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
// Yumemi. A cleared story ends with STAGE_CLEAR, which score records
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

typedef enum {
    SESSION_NEXT_BATTLE,
    SESSION_MATCH_OVER,
    SESSION_DIALOGUE,
    SESSION_FINAL_DIALOGUE,
    SESSION_ENDING,
} SESSION_ROUTE;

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
} SESSION;

void Session_Init(SESSION *session, const SETTINGS *settings);

// Returns the CHARACTER, or -1 for a non-character ID.
int32_t Session_GetCharacter(uint8_t paletted);

// Decrements player zero's skill for hits and Bomb use, including versus play.
void Session_ReduceSkill(SESSION *session, uint8_t player);

void Session_BeginStory(SESSION *session);

// Selects human/CPU, human/human or CPU/CPU with choice 0, 1 or 2.
RESULT Session_BeginVersus(SESSION *session, uint8_t choice);

// Chooses the story route with a local LCG, keeping the session seed.
RESULT Session_ChooseOpponents(SESSION *session);

void Session_BeginDemo(SESSION *session);

// Chooses the next story scene after the stage advances and makes the
// next opponent player one. Returns SESSION_MATCH_OVER outside story
// mode or after player zero loses.
SESSION_ROUTE Session_NextScene(SESSION *session);

void Session_Reseed(SESSION *session, uint32_t seed);
void Session_AdvanceSeed(SESSION *session);

// Gives both players character ID 1 before a versus selection.
void Session_ResetCharacters(SESSION *session);

// Moves a player's character ID to the other palette bank of the same
// character; palette is the bank the ID is in now.
void Session_SwitchPalette(SESSION *session, uint8_t player, uint8_t palette);

// Flips fast_title and returns its previous value, so the title
// alternates between its full and its fast entrance.
bool Session_FlipFastTitle(SESSION *session);

void Session_RecordWinner(SESSION *session, uint8_t winner);
void Session_AddLife(SESSION *session);
void Session_LoseLife(SESSION *session);
void Session_UseCredit(SESSION *session);

// Steps back one stage and restores two lives to replay it after a
// continue.
void Session_Continue(SESSION *session);

// Cycles the rank by delta through its four values.
void Session_ChangeRank(SESSION *session, int8_t delta);

// Switches music between on and off.
void Session_ToggleMusic(SESSION *session);

// Marks whether the scores screen only shows the table; a view sets stage
// 255, which no run reaches.
void Session_ShowScores(SESSION *session, bool view);

void Session_AdvanceStage(SESSION *session);

// Marks the story as finished by setting stage 99.
void Session_FinishStory(SESSION *session);

// Leaves a versus mode for no mode; other modes stay.
void Session_CancelVersus(SESSION *session);
