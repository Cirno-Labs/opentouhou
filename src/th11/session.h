#pragma once

#include "th11/frame_timer.h"

#include "core/base/result.h"

#include <stdint.h>

// Holds the choices and counters of the run and its stages' files, read
// through g_Session.

// Names the playable characters.
typedef enum : int32_t {
    CHARACTER_REIMU,
    CHARACTER_MARISA,
    CHARACTER_COUNT,
} CHARACTER;

// Counts each character's partners.
#define PARTNER_COUNT 3

// Names the difficulties, as run.difficulty holds them.
typedef enum : int32_t {
    DIFFICULTY_EASY,
    DIFFICULTY_NORMAL,
    DIFFICULTY_HARD,
    DIFFICULTY_LUNATIC,
    DIFFICULTY_EXTRA,
    DIFFICULTY_COUNT,
} DIFFICULTY;

// Names the stages, as run.stage holds them.
typedef enum : int32_t {
    STAGE_1 = 1,
    STAGE_2,
    STAGE_3,
    STAGE_4,
    STAGE_5,
    STAGE_6,
    STAGE_EXTRA,
} STAGE_NUMBER;

// Holds the most lives that the panel shows and an extend gives.
#define SESSION_LIVES_MAX 9
// Counts the life fragments that make a life.
#define SESSION_FRAGMENTS_PER_LIFE 5
// Holds the gauge value at which the gauge is full.
#define SESSION_GAUGE_FULL 10000
// Bounds the gauge value above full.
#define SESSION_GAUGE_MAX 13000
#define SESSION_GRAZE_MAX 99999999

// Names the files and songs of one stage.
typedef struct {
    const char *background_path; // .std
    const char *enemy_anm_path;
    const char *ecl_path;
    const char *music_paths[2]; // the stage's song and the boss's
    // The dialogue of each character with each partner.
    const char *msg_paths[CHARACTER_COUNT][PARTNER_COUNT];
    const char *logo_anm_path;
    // The music room's pieces of the two songs, which playing them marks as
    // heard.
    int32_t bgm[2];
} SESSION_STAGE_ROUTE;

typedef struct {
    struct {
        // Counts in units of ten points.
        int32_t value;
        int32_t high; // the best of the list the run would enter
        int32_t high_continues; // the continues of that best entry
        // The run's score has become the high score.
        bool raised;
    } score;
    struct {
        int32_t lives;
        int32_t fragments; // of a life, up to SESSION_FRAGMENTS_PER_LIFE
        int32_t power;
        // The shot's most power, set by Session_SetPowerLimits.
        int32_t power_max;
        // The power of one level, set by Session_SetPowerLimits.
        int32_t power_unit;
        int32_t continues; // up to 9
        int32_t extends; // the extends that the score gave
    } player;
    // Raises the point items' value.
    struct {
        int32_t value; // in hundredths of a displayed point
        int32_t initial; // the difficulty's start, which deaths go back to
        int32_t maximum; // the difficulty's cap
    } point;
    struct {
        int32_t value; // SESSION_GAUGE_FULL is a full gauge
        // Drains once timer runs out, and never stays above value.
        int32_t secondary;
        // Counts down the frames that hold the gauge after Session_AddGauge.
        FRAME_TIMER timer;
    } gauge;
    int32_t rank;
    int32_t graze;
    // Counts the frames of the stage script, for the hints.
    struct {
        int32_t base; // the stage part that runs
        int32_t stage_frames;
        int32_t base_frames; // since base was set
    } timeline;
    struct {
        int32_t character; // a CHARACTER
        int32_t partner; // from 0 below PARTNER_COUNT
        int32_t difficulty; // a DIFFICULTY
        int32_t stage; // a STAGE_NUMBER
        // The stage the game started on, which a retry goes back to.
        int32_t initial_stage;
        // The lives a practice starts with, less one; 0 gives 9.
        int32_t practice_lives;
        bool practice; // a stage practice
        bool in_replay;
        bool in_demo;
        bool stage_cleared; // play reaches the stage by clearing the one before
        // The next Session_StartGame continues this game.
        bool continuing;
    } run;
} SESSION;

extern const SESSION *const g_Session;

// Clears the run: Reimu with partner 0, Normal, stage 1, no practice. The
// power limits are 0 and 1 until Session_SetPowerLimits.
void Session_Reset(void);

// Replaces the session with state, as a replay stage starts it.
void Session_Restore(const SESSION *state);

void Session_SetCharacter(int32_t character);
void Session_SetPartner(int32_t partner);
void Session_SetDifficulty(int32_t difficulty);
void Session_SetPractice(bool practice);
void Session_SetStage(int32_t stage);
void Session_SetReplay(bool in_replay);
void Session_SetDemo(bool in_demo);
void Session_SetStageCleared(bool cleared);
void Session_SetPracticeLives(int32_t lives);

// Sets the shot's most power and the power of one level. A negative
// maximum or a unit below 1 is a failure and changes nothing.
RESULT Session_SetPowerLimits(int32_t maximum, int32_t unit);

// Returns the files and songs of run.stage, or nullptr outside 0 to 7.
const SESSION_STAGE_ROUTE *Session_GetRoute(void);

// Returns the files and songs of stage, or nullptr outside 0 to 7. Stage 0
// is the debug stage.
const SESSION_STAGE_ROUTE *Session_GetStageRoute(int32_t stage);

// Starts the counters of a new game, as its first stage loads: high holds
// high_score of high_continues, the score is 0, 2 lives (a practice's
// own), no continues or extends, no rank, and no power on stage 1 or
// Extra but the most on a later one. Extra plays on Extra difficulty. A
// game that continues keeps its continues and starts the rank at -512.
// An invalid choice or power limit is a failure and changes nothing.
RESULT Session_StartGame(int32_t high_score, int32_t high_continues);

// Counts a continue, up to 9, and makes the next Session_StartGame
// continue the game. On the stage the game started on, counts nothing and
// makes it start a new game.
void Session_Continue(void);

// Goes back to the stage the game started on, for a new game.
void Session_Retry(void);

// Keeps the score as the high score when it is higher.
void Session_KeepHighScore(void);

// Makes score, in units of ten, the high score, with the run's continues.
void Session_RaiseHighScore(int32_t score);

// Empties the gauge and its hold, and starts the hint timeline at base 0.
void Session_StartStage(void);

// Moves the stage on after a clear, up to Extra.
void Session_AdvanceStage(void);

// Counts a frame of the stage and of its base.
void Session_AdvanceClock(void);

// Starts the frame counts of the stage and of its base again from 0.
void Session_StartClock(void);

// Sets the base whose frames the timeline counts. A new base counts from
// 0.
void Session_SetHintBase(int32_t base);

void Session_SetPower(int32_t power);

// Adds amount to the power, up to power_max, unless it is there already.
// Returns whether the power reached a new level.
bool Session_AddPower(int32_t amount);

// Adds a life, up to SESSION_LIVES_MAX. Returns whether it did.
bool Session_AddLife(void);

// Adds a life fragment, and a life with the last of a set. At most lives,
// empties the fragments instead. Returns whether a life was added.
bool Session_AddLifeFragment(void);

// Counts an extend of the score and adds a life. Returns whether the life
// was added.
bool Session_Extend(void);

// Takes a life, takes 100000 from the point items' value, down to its
// start, and takes 1024 from the rank.
void Session_LoseLife(void);

// Adds tens, in units of ten points, to the score, which stops at
// 999999999.
void Session_AddScore(int32_t tens);

// Adds points to the score, cut to units of ten.
void Session_AddPoints(int32_t points);

// Adds the stage clear bonus, (stage + lives) * 1000000 points, to the
// score and returns it.
int32_t Session_AddStageBonus(void);

// Adds amount, in hundredths of a point, to the point items' value, up to
// its cap.
void Session_AddPointValue(int32_t amount);

// Adds amount to the gauge, up to SESSION_GAUGE_MAX, and holds it for 10
// frames.
void Session_AddGauge(int32_t amount);

// Fills the gauge while the player stands near the top of the playfield
// and drains it otherwise. The secondary gauge drains once the hold,
// counted at speed, ends.
void Session_UpdateGauge(float player_y, float speed);

// Empties the gauge but keeps the secondary gauge.
void Session_EmptyGauge(void);

// Counts a graze, up to SESSION_GRAZE_MAX.
void Session_AddGraze(void);

// Adds delta to the rank, which stays from -1024 to 1024.
void Session_AddRank(int32_t delta);
