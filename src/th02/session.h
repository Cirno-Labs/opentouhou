#pragma once

// The run's state that the original hands from program to program through
// its resident segment: difficulty, stage, score, power, lives, bombs and the
// continues used, set up for a new game or an Extra start.

#include "th02/audio.h"
#include "th02/settings.h"

#define SESSION_EXTRA_DIFFICULTY 4

// Raised after shot selection, before MAIN or MAINE starts; data is the
// SESSION, which a subscriber may change.
#define PROGRAM_EVENT_START "program/start"

// Names the stages, as session.stage holds them. The main game ends after
// STAGE_5. The ending runs as STAGE_ENDING, which high scores keep for a
// clear.
typedef enum {
    STAGE_1 = 0,
    STAGE_2 = 1,
    STAGE_3 = 2,
    STAGE_4 = 3,
    STAGE_5 = 4,
    STAGE_EXTRA = 5,
    STAGE_COUNT = 6,
    STAGE_ENDING = 127,
} STAGE_NUMBER;

// Names the three shot types, as session.shot_type holds them.
typedef enum {
    SHOT_TYPE_MOBILITY = 0,
    SHOT_TYPE_DEFENSE = 1,
    SHOT_TYPE_ATTACK = 2,
    SHOT_TYPE_COUNT = 3,
} SHOT_TYPE_ID;

typedef struct {
    uint8_t stage;
    int8_t debug;
    int32_t score;
    uint16_t continues_used;
    int8_t bombs;
    int8_t lives;
    int8_t difficulty;
    int8_t start_power;
    int8_t music;
    uint8_t start_bombs;
    uint8_t start_lives;
    int32_t frame;
    int16_t unused_1;
    int8_t unused_2;
    uint8_t opening_return;
    bool reduce_effects;
    int8_t unused_3;
    uint8_t shot_type;
    int8_t demo_num;
    int16_t skill;
    int16_t unused_4;
    int32_t highest_score;
} SESSION;

typedef struct {
    SOUND_EFFECT force_effect;
    uint16_t wait_frames;
    bool save_settings;
    bool select_shot;
    bool enter_main;
} SESSION_EVENTS;

typedef struct {
    int8_t stage;
    int8_t lives;
    int8_t bombs;
    int8_t difficulty;
    uint8_t power;
    int16_t performance;
    int16_t big_power_override;
} SESSION_ENTRY;

// The run's session, which only the Session_* verbs change.
extern const SESSION *const g_Session;

// Clears the session, once per process; new games keep reserved fields.
void Session_Init(void);

// Cancels a pending new game.
void Session_CancelStart(void);

// Begins a new game with the item sound and a 20-frame wait before
// FinishStart.
SESSION_EVENTS Session_BeginStart(bool extra);

// Starts the new game, keeping frame, skill, shot, debug and reduced effects;
// Extra starts at difficulty 4, stage 5, with two spare lives and one bomb.
SESSION_EVENTS Session_FinishStart(const SETTINGS *settings);

// Starts a demo, keeping stage, score, power, frame and high score.
SESSION_EVENTS Session_BeginDemo(const SETTINGS *settings, uint8_t demo);

// Sets the demo's stage, shot and frame 18.
void Session_ConfigureDemo(void);

// Fills the MAIN entry from the start counters, not the remaining ones,
// with zero power raised to one.
void Session_EnterMain(SESSION_ENTRY *entry);

void Session_ChooseShot(uint8_t shot);

// Raises PROGRAM_EVENT_START with the session before MAIN or MAINE starts.
void Session_Announce(void);

// Counts a frame of the title, the options or a stage, wrapping at 2^32.
void Session_AdvanceFrame(void);

void Session_AdvanceStage(void);

// Moves to STAGE_ENDING after the final boss or the Extra bonus.
void Session_FinishStory(void);

// Keeps the higher of the score and the highest score, and counts the
// continue.
void Session_Continue(void);

// Keeps a run's score, in registration units, and the lives and bombs left.
void Session_Store(int32_t score, int8_t lives, int8_t bombs);

// Keeps the power a continue resumes with.
void Session_StorePower(int8_t power);

// Raises the highest score to score if it is higher.
void Session_RaiseHighest(int32_t score);

void Session_SetSkill(int16_t skill);

void Session_SetReduceEffects(bool reduce);

// Clears reduced effects and sets the reserved field the options reset
// sets.
void Session_ResetOptions(void);
